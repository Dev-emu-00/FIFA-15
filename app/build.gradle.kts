
plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.fifa15.android"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.fifa15.android"

        minSdk = 23
        targetSdk = 35

        versionCode = 2
        versionName = "0.2.0"

        ndk {
            abiFilters += "arm64-v8a"
        }
    }
}
