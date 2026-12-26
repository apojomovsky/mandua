# Found by name from C++; see bridge/jni.cc.
-keep class app.mandua.core.CoreException { <init>(byte[]); }
-keep class * implements app.mandua.core.Bridge$Listener { void onEvent(byte[]); }
-keepclasseswithmembernames class app.mandua.core.Bridge { native <methods>; }
