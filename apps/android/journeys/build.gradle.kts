plugins { id("com.android.test") }

// Uses the app as people get it, from outside.
android {
    namespace = "app.mandua.journeys"
    compileSdk { version = release(37) { minorApiLevel = 1 } }
    buildToolsVersion = "37.0.0"
    targetProjectPath = ":app"
    experimentalProperties["android.experimental.self-instrumenting"] = true
    defaultConfig {
        minSdk = 30
        targetSdk = 37
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }
    buildTypes { create("release") { signingConfig = signingConfigs["debug"] } }
}

androidComponents { beforeVariants { it.enable = it.buildType == "release" } }

kotlin { compilerOptions { allWarningsAsErrors = true } }

dependencies {
    implementation("androidx.test:runner:1.7.0")
    implementation("androidx.test.ext:junit:1.3.0")
    implementation("androidx.test.uiautomator:uiautomator:2.4.1")
}
