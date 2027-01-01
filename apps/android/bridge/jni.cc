// What Kotlin calls; see Bridge.kt. Text goes as UTF-8 bytes, since the strings
// of JNI have an encoding of their own that cannot hold every character.
#include <jni.h>

#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mandua/diagram.h"
#include "mandua/files.h"
#include "mandua/language.h"
#include "mandua/notes_folder.h"
#include "mandua/pdf.h"
#include "mandua/places.h"
#include "mandua/settings.h"
#include "mandua/table.h"

#include "android/bridge/notebook.h"
#include "android/bridge/sketches.h"

namespace {

using mandua::android::Notebook;

JavaVM* machine = nullptr;

std::string FromBytes(JNIEnv* env, jbyteArray bytes) {
  std::string text(static_cast<std::size_t>(env->GetArrayLength(bytes)), '\0');
  env->GetByteArrayRegion(bytes, 0, static_cast<jsize>(text.size()),
                          reinterpret_cast<jbyte*>(text.data()));
  return text;
}

jbyteArray ToBytes(JNIEnv* env, std::string_view text) {
  const auto size = static_cast<jsize>(text.size());
  jbyteArray bytes = env->NewByteArray(size);
  if (bytes != nullptr) {
    env->SetByteArrayRegion(bytes, 0, size,
                            reinterpret_cast<const jbyte*>(text.data()));
  }
  return bytes;
}

jintArray ToInts(JNIEnv* env, const std::vector<std::int32_t>& numbers) {
  const auto size = static_cast<jsize>(numbers.size());
  jintArray array = env->NewIntArray(size);
  if (array != nullptr) env->SetIntArrayRegion(array, 0, size, numbers.data());
  return array;
}

void Throw(JNIEnv* env, std::string_view message) {
  jclass type = env->FindClass("app/mandua/core/CoreException");
  if (type == nullptr) return;
  const jmethodID create = env->GetMethodID(type, "<init>", "([B)V");
  jobject error = env->NewObject(type, create, ToBytes(env, message));
  if (error != nullptr) env->Throw(static_cast<jthrowable>(error));
}

// No exception of C++ may reach Java.
template <typename Result, typename Work>
Result Guard(JNIEnv* env, Result otherwise, Work work) {
  try {
    return work();
  } catch (const std::exception& error) {
    Throw(env, error.what());
  } catch (...) {
    Throw(env, "Something failed");
  }
  return otherwise;
}

// An object of Kotlin that hears about events on any thread.
class Ear {
 public:
  Ear(JNIEnv* env, jobject listener)
      : listener_(env->NewGlobalRef(listener)),
        method_(env->GetMethodID(env->GetObjectClass(listener), "onEvent",
                                 "([B)V")) {}
  ~Ear() {
    WithThread([this](JNIEnv* env) {
      env->DeleteGlobalRef(listener_);
    });
  }
  Ear(const Ear&) = delete;
  Ear& operator=(const Ear&) = delete;

  void Tell(std::string_view event) const {
    WithThread([&](JNIEnv* env) {
      jbyteArray bytes = ToBytes(env, event);
      env->CallVoidMethod(listener_, method_, bytes);
      if (env->ExceptionCheck() == JNI_TRUE) env->ExceptionClear();
      env->DeleteLocalRef(bytes);
    });
  }

 private:
  template <typename Work>
  static void WithThread(Work work) {
    JNIEnv* env = nullptr;
    if (machine->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) ==
        JNI_OK) {
      return work(env);
    }
#ifdef __ANDROID__
    const jint attached = machine->AttachCurrentThread(&env, nullptr);
#else
    const jint attached =
        machine->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr);
#endif
    if (attached != JNI_OK) return;
    work(env);
    machine->DetachCurrentThread();
  }

  jobject listener_;
  jmethodID method_;
};

std::vector<std::filesystem::path>& Fonts() {
  static std::vector<std::filesystem::path> fonts;
  return fonts;
}

}  // namespace

extern "C" {

JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void* /*reserved*/) {
  machine = vm;
  return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL Java_app_mandua_core_Bridge_prepare(
    JNIEnv* env, jobject /*self*/, jbyteArray home, jbyteArray name,
    jboolean tablet, jobjectArray fonts) {
  Guard(env, 0, [&] {
    mandua::Places places;
    places.home = mandua::PathFromUtf8(FromBytes(env, home));
    places.config = places.home / "config";
    places.state = places.home / "state";
    places.device_name = FromBytes(env, name);
    places.device_system = "Android";
    places.device_form = tablet == JNI_TRUE ? mandua::DeviceForm::kTablet
                                            : mandua::DeviceForm::kPhone;
    mandua::SetPlaces(places);
    Fonts().clear();
    for (jsize i = 0; i < env->GetArrayLength(fonts); ++i) {
      auto* const font =
          static_cast<jbyteArray>(env->GetObjectArrayElement(fonts, i));
      Fonts().push_back(mandua::PathFromUtf8(FromBytes(env, font)));
    }
    return 0;
  });
}

// The texts too, as the screens are not made here: each and its translation.
JNIEXPORT jobjectArray JNICALL Java_app_mandua_core_Bridge_speak(
    JNIEnv* env, jobject /*self*/, jbyteArray root, jbyteArray locale,
    jbyteArray setting) {
  return Guard(env, jobjectArray{nullptr}, [&] {
    auto chosen = FromBytes(env, setting);
    if (chosen.empty()) {
      chosen = mandua::LoadSettings(mandua::PathFromUtf8(FromBytes(env, root)))
                   .language;
    }
    mandua::Speak(chosen, FromBytes(env, locale));
    const auto texts = mandua::Translations();
    jobjectArray all = env->NewObjectArray(static_cast<jsize>(2 * texts.size()),
                                           env->FindClass("[B"), nullptr);
    jsize next = 0;
    for (const auto& [english, other] : texts) {
      for (const auto text : {english, other}) {
        jbyteArray bytes = ToBytes(env, text);
        env->SetObjectArrayElement(all, next++, bytes);
        env->DeleteLocalRef(bytes);
      }
    }
    return all;
  });
}

JNIEXPORT jlong JNICALL Java_app_mandua_core_Bridge_open(JNIEnv* env,
                                                         jobject /*self*/,
                                                         jbyteArray root,
                                                         jobject listener) {
  return Guard(env, jlong{0}, [&] {
    auto ear = std::make_shared<Ear>(env, listener);
    auto notebook =
        std::make_unique<Notebook>(mandua::PathFromUtf8(FromBytes(env, root)),
                                   [ear](std::string_view event) {
                                     ear->Tell(event);
                                   });
    return reinterpret_cast<jlong>(notebook.release());
  });
}

JNIEXPORT void JNICALL Java_app_mandua_core_Bridge_close(JNIEnv* /*env*/,
                                                         jobject /*self*/,
                                                         jlong handle) {
  delete reinterpret_cast<Notebook*>(handle);
}

JNIEXPORT jbyteArray JNICALL
Java_app_mandua_core_Bridge_call(JNIEnv* env, jobject /*self*/, jlong handle,
                                 jbyteArray action, jbyteArray details) {
  return Guard(env, jbyteArray{nullptr}, [&] {
    return ToBytes(env, reinterpret_cast<Notebook*>(handle)->Call(
                            FromBytes(env, action), FromBytes(env, details)));
  });
}

JNIEXPORT jboolean JNICALL Java_app_mandua_core_Bridge_synchronizeOnce(
    JNIEnv* env, jobject /*self*/, jbyteArray root) {
  return Guard(env, jboolean{JNI_FALSE}, [&] {
    return static_cast<jboolean>(mandua::android::SynchronizeOnce(
        mandua::PathFromUtf8(FromBytes(env, root))));
  });
}

// Runs, glyphs, insets with their sources, and dates with their labels; see
// Appearance.
JNIEXPORT jobjectArray JNICALL Java_app_mandua_core_Bridge_look(
    JNIEnv* env, jobject /*self*/, jbyteArray text, jbyteArray missing) {
  return Guard(env, jobjectArray{nullptr}, [&] {
    // One target on each line.
    std::set<std::string> targets;
    std::istringstream lines(FromBytes(env, missing));
    for (std::string line; std::getline(lines, line);) targets.insert(line);
    const auto look = mandua::android::LookOf(FromBytes(env, text), targets);
    const auto texts = [env](const std::vector<std::string>& from) {
      jobjectArray to = env->NewObjectArray(static_cast<jsize>(from.size()),
                                            env->FindClass("[B"), nullptr);
      for (std::size_t i = 0; i < from.size(); ++i) {
        jbyteArray one = ToBytes(env, from[i]);
        env->SetObjectArrayElement(to, static_cast<jsize>(i), one);
        env->DeleteLocalRef(one);
      }
      return to;
    };
    jobjectArray all =
        env->NewObjectArray(6, env->FindClass("java/lang/Object"), nullptr);
    env->SetObjectArrayElement(all, 0, ToInts(env, look.runs));
    env->SetObjectArrayElement(all, 1, ToInts(env, look.glyphs));
    env->SetObjectArrayElement(all, 2, ToInts(env, look.insets));
    env->SetObjectArrayElement(all, 3, texts(look.sources));
    env->SetObjectArrayElement(all, 4, ToInts(env, look.dates));
    env->SetObjectArrayElement(all, 5, texts(look.labels));
    return all;
  });
}

JNIEXPORT jdoubleArray JNICALL Java_app_mandua_core_Bridge_columns(
    JNIEnv* env, jobject /*self*/, jdoubleArray least, jdoubleArray most,
    jdouble room) {
  return Guard(env, jdoubleArray{nullptr}, [&] {
    const auto read = [env](jdoubleArray from) {
      std::vector<double> all(
          static_cast<std::size_t>(env->GetArrayLength(from)));
      env->GetDoubleArrayRegion(from, 0, static_cast<jsize>(all.size()),
                                all.data());
      return all;
    };
    const auto widths =
        mandua::markdown::ShareColumns(read(least), read(most), room);
    jdoubleArray all = env->NewDoubleArray(static_cast<jsize>(widths.size()));
    env->SetDoubleArrayRegion(all, 0, static_cast<jsize>(widths.size()),
                              widths.data());
    return all;
  });
}

// Every drawing of connecting devices; see Sketch.kt.
JNIEXPORT jbyteArray JNICALL
Java_app_mandua_core_Bridge_sketches(JNIEnv* env, jobject /*self*/) {
  return Guard(env, jbyteArray{nullptr}, [&] {
    return ToBytes(env, mandua::android::Sketches());
  });
}

// A PNG file; if it cannot be drawn, throws the reason.
JNIEXPORT jbyteArray JNICALL Java_app_mandua_core_Bridge_picture(
    JNIEnv* env, jobject /*self*/, jbyteArray source, jboolean dark,
    jdouble scale, jint width, jobjectArray colours) {
  return Guard(env, jbyteArray{nullptr}, [&] {
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    static mandua::Diagrams diagrams(Fonts());
    const auto colour = [&](jsize i) {
      return FromBytes(
          env, static_cast<jbyteArray>(env->GetObjectArrayElement(colours, i)));
    };
    mandua::PictureLook look;
    look.dark = dark == JNI_TRUE;
    look.scale = scale;
    look.width = width;
    look.colours = mandua::DiagramColours{colour(0), colour(1), colour(2),
                                          colour(3), colour(4)};
    const auto drawing = diagrams.Picture(FromBytes(env, source), look);
    if (drawing->content.empty()) {
      Throw(env, drawing->problem);
      return jbyteArray{nullptr};
    }
    return ToBytes(env, drawing->content);
  });
}

// Writes a PDF file for a profile, or for the last one used if it is empty.
// Gives which one it was, how many pages it has, and then its problems.
JNIEXPORT jobjectArray JNICALL Java_app_mandua_core_Bridge_exportPdf(
    JNIEnv* env, jobject /*self*/, jbyteArray root, jbyteArray id,
    jbyteArray text, jbyteArray file, jbyteArray wanted) {
  return Guard(env, jobjectArray{nullptr}, [&] {
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    static mandua::pdf::Exporter exporter(Fonts());
    const auto notes = mandua::PathFromUtf8(FromBytes(env, root));
    const auto name = FromBytes(env, wanted);
    // A page of the app itself, whatever the user prefers for the notes.
    const bool sheet = name == "sheet";
    const auto profile = sheet          ? mandua::pdf::Profile::kPage
                         : name.empty() ? mandua::pdf::LastProfile(notes)
                                        : mandua::pdf::ProfileOf(name);
    const std::string key(mandua::pdf::NameOf(profile).key);
    const auto document = exporter.Export(
        {notes, FromBytes(env, id), FromBytes(env, text)},
        sheet ? mandua::pdf::Format() : mandua::pdf::FormatOf(profile, notes));
    mandua::pdf::Save(mandua::PathFromUtf8(FromBytes(env, file)), document);
    if (!sheet && !name.empty()) mandua::RememberExportProfile(key);
    std::vector<std::string> told = {key, std::to_string(document.pages)};
    told.insert(told.end(), document.problems.begin(), document.problems.end());
    jobjectArray all = env->NewObjectArray(static_cast<jsize>(told.size()),
                                           env->FindClass("[B"), nullptr);
    for (std::size_t i = 0; i < told.size(); ++i) {
      jbyteArray line = ToBytes(env, told[i]);
      env->SetObjectArrayElement(all, static_cast<jsize>(i), line);
      env->DeleteLocalRef(line);
    }
    return all;
  });
}

}  // extern "C"
