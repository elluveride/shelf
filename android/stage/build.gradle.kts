plugins { alias(libs.plugins.android) }

android {
    namespace = "org.shelf.stage"
    compileSdk { version = release(37) { minorApiLevel = 2 } }
    defaultConfig { applicationId = "org.shelf.stage"; minSdk = 33; targetSdk = 36; versionCode = 1; versionName = "1" }
    compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
}
