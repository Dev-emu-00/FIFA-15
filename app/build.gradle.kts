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

        versionCode = 3
        versionName = "0.3.0"
        

        ndk {
            abiFilters += "arm64-v8a"
        }
    }
}
