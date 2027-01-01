plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.plugin.compose")
    id("org.jetbrains.kotlin.plugin.serialization")
}

// Made by CMake and copied there by `make`: the library for each processor and the fonts.
val native = rootProject.file(providers.gradleProperty("mandua.build").get())

// One version for every program.
val numbers =
    Regex("""project\(mandua VERSION (\d+)\.(\d+)\.(\d+)""")
        .find(rootProject.file("../../CMakeLists.txt").readText())!!
        .groupValues
        .drop(1)
        .map(String::toInt)

// Android itself, for the tests of screens on a computer. The version is the one that
// Robolectric asks for.
val androidJar = configurations.create("androidJar") { isTransitive = false }
val androidJars = layout.buildDirectory.dir("android-jar")
val androidOnComputer =
    tasks.register<Sync>("androidOnComputer") {
        from(androidJar)
        into(androidJars)
    }

android {
    namespace = "app.mandua"
    compileSdk { version = release(37) { minorApiLevel = 1 } }
    buildToolsVersion = "37.0.0"
    defaultConfig {
        // Belongs to who publishes it, and can never change.
        applicationId = "io.github.apojomovsky.mandua"
        minSdk = 30
        targetSdk = 37
        versionCode = numbers[0] * 10000 + numbers[1] * 100 + numbers[2]
        versionName = numbers.joinToString(".")
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }
    sourceSets["main"].jniLibs.directories.add(native.resolve("jniLibs").path)
    sourceSets["main"].assets.directories.add(native.resolve("assets").path)
    signingConfigs {
        create("own") {
            // One's own key, so that a new version can replace the last one.
            storeFile = rootProject.file(providers.gradleProperty("mandua.key").get())
            storePassword = "mandua"
            keyAlias = "mandua"
            keyPassword = "mandua"
        }
    }
    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "rules.pro")
            signingConfig = signingConfigs["own"]
        }
        debug { signingConfig = signingConfigs["own"] }
    }
    // One for phones and one for the emulator, as the library is most of the size.
    // The store makes them itself from a bundle.
    val processors = arrayOf("arm64-v8a", "x86_64")
    val bundled = providers.gradleProperty("mandua.bundle").isPresent
    splits {
        abi {
            isEnable = !bundled
            reset()
            include(*processors)
        }
    }
    // Or it would offer the app to phones of 32 bits, as a library has a part for them.
    if (bundled) defaultConfig.ndk.abiFilters += processors
    // The store would leave out the languages that the phone does not use, and the one of
    // the app is chosen apart.
    bundle { language { enableSplit = false } }
    buildFeatures { compose = true }
    lint {
        warningsAsErrors = true
        // New versions of libraries are taken on purpose, not when they come out.
        disable += setOf("GradleDependency", "NewerVersionAvailable", "AndroidGradlePluginVersion")
    }
    testOptions.unitTests.isIncludeAndroidResources = true
    testOptions.unitTests.all {
        val computer = rootProject.file(providers.gradleProperty("mandua.computer").get())
        val library = computer.resolve("libmandua_android.so")
        it.systemProperty("mandua.library", library.path)
        // Gradle sees the path by itself, but not that the library is another.
        it.inputs.file(library).withPathSensitivity(PathSensitivity.NONE)
        it.systemProperty("mandua.fonts", native.resolve("assets/fonts").path)
        it.dependsOn(androidOnComputer)
        it.systemProperty("mandua.pictures", native.resolve("../screenshots/screens").path)
        // Draws as a phone does, to take pictures.
        it.systemProperty("robolectric.pixelCopyRenderMode", "hardware")
        it.systemProperty("robolectric.offline", "true")
        it.systemProperty("robolectric.dependency.dir", androidJars.get().asFile.path)
        // As on a phone, for the names of files.
        it.environment("LC_ALL", "C.UTF-8")
        it.testLogging {
            events("failed")
            exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL
        }
    }
}

kotlin { compilerOptions { allWarningsAsErrors = true } }

dependencies {
    implementation(platform("androidx.compose:compose-bom:2026.12.00"))
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.13.1")
    implementation("androidx.core:core-ktx:1.20.0")
    implementation("androidx.lifecycle:lifecycle-process:2.11.1")
    implementation("androidx.work:work-runtime:2.12.0")
    implementation("org.jetbrains.kotlinx:kotlinx-serialization-json:1.13.0")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.11.0")
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.robolectric:robolectric:4.18.1")
    testImplementation("androidx.compose.ui:ui-test-junit4")
    androidJar("org.robolectric:android-all-instrumented:17-robolectric-16653203-i7")
    testImplementation("org.jetbrains.kotlinx:kotlinx-coroutines-test:1.11.0")
    androidTestImplementation("androidx.test:runner:1.7.0")
    androidTestImplementation("androidx.test:core:1.7.0")
    androidTestImplementation("androidx.test.ext:junit:1.3.0")
}
