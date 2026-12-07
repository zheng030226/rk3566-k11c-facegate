plugins {
    alias(libs.plugins.android.application)
}

android {
    namespace = "com.k11c.facegate"
    compileSdk {
        version = release(37)
    }

    defaultConfig {
        applicationId = "com.k11c.facegate"
        minSdk = 26
        targetSdk = 33
        versionCode = 1
        versionName = "1.0"

        ndk {
            abiFilters.add("arm64-v8a")
        }

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }

    buildTypes {
        release {
            optimization {
                enable = true
                packageScope = setOf("androidx.**", "kotlin.**", "kotlinx.**")
            }
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
        }
    }
    buildFeatures {
        viewBinding = true
    }
    // ★ 新增第 1 处（下面这 3 行）：防止打包压缩 .tflite 模型
    androidResources {
        noCompress.add("tflite")
    }
}

dependencies {
    implementation("com.google.mlkit:face-detection:16.1.7")
    // ★ 新增第 2 处（下面这 1 行）：引入 TFLite 引擎
    implementation("org.tensorflow:tensorflow-lite:2.17.0")
    implementation(libs.appcompat)
    implementation(libs.constraintlayout)
    implementation(libs.material)
    testImplementation(libs.junit)
    androidTestImplementation(libs.espresso.core)
    androidTestImplementation(libs.ext.junit)
}