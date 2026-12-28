plugins {
    id("com.android.application") version "9.5.3" apply false
    id("com.android.test") version "9.5.3" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.4.21" apply false
    id("org.jetbrains.kotlin.plugin.serialization") version "2.4.21" apply false
}

// Outside of the sources, with everything else that is built.
val output = file(providers.gradleProperty("mandua.build").get())

allprojects { layout.buildDirectory = output.resolve("gradle/${project.name}") }
