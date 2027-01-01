import groovy.json.JsonSlurper

plugins {
    alias(libs.plugins.android)
    alias(libs.plugins.compose)
}

/** Shelf's look for the phone: the values come out of design/tokens.json at every build, nothing is copied by hand */
abstract class Tokens : DefaultTask() {
    @get:InputFile @get:PathSensitive(PathSensitivity.NONE) abstract val tokens: RegularFileProperty
    @get:OutputDirectory abstract val out: DirectoryProperty

    @TaskAction fun write() {
        @Suppress("UNCHECKED_CAST")
        fun at(path: String): Any = path.split('.').fold(JsonSlurper().parse(tokens.get().asFile) as Any) { o, k -> (o as Map<String, Any>)[k] ?: error("design/tokens.json: no $path") }
        fun number(path: String) = (at(path) as Number).toFloat()
        fun color(v: Any): String = when (v) {
            is String -> "Color(0xFF${v.removePrefix("#").uppercase()})"
            is List<*> -> "Color(${v.joinToString(", ")})"
            is Map<*, *> -> "Color(${(v["rgb"] as List<*>).joinToString(", ")}, ${Math.round((v["a"] as Number).toFloat() * 255)})"
            else -> error(v)
        }
        val colors = mapOf("accent" to "color.accent.presets.blue", "label" to "color.label.primary", "secondary" to "color.settings.sidebarSecondary", "secondaryContrast" to "color.label.secondary.contrast",
            "tertiary" to "color.label.tertiary", "separator" to "color.separator", "separatorContrast" to "color.separator.contrast", "page" to "color.window.background", "group" to "color.settings.content",
            "control" to "color.settings.control", "on" to "color.settings.statusOn", "pressed" to "color.settings.rowPressed", "red" to "color.accent.presets.red", "glassTint" to "glass.tint")
        val numbers = mapOf("glassSaturation" to "glass.saturation", "glassTintAlpha" to "glass.lightTintMin", "glassBand" to "glass.edgeLens.bandPx", "glassStrength" to "glass.edgeLens.maxDisplacementPx",
            "glassRimWidth" to "glass.specular.widthPx", "glassRimAlpha" to "glass.specular.alpha", "glassGlow" to "glass.specular.fadePx", "glassEdgeWidth" to "glass.edgeDarken.widthPx", "glassEdgeAlpha" to "glass.edgeDarken.alpha",
            "glassNoise" to "glass.noise", "springResponse" to "motion.spring.response", "springDamping" to "motion.spring.damping", "momentumDamping" to "motion.springMomentum.damping",
            "growResponse" to "motion.springs.popoverGrow.response", "growDamping" to "motion.springs.popoverGrow.damping", "crossfadeMs" to "motion.reduceMotionCrossfadeMs")
        out.get().file("org/shelf/phone/ui/Tokens.kt").asFile.apply { parentFile.mkdirs() }.writeText(buildString {
            appendLine("// Made by app/build.gradle.kts from design/tokens.json. Don't edit.\npackage org.shelf.phone.ui\n\nimport androidx.compose.ui.graphics.Color\n")
            appendLine("class Colors(" + colors.keys.joinToString { "val $it: Color" } + ")\n\nobject Tokens {")
            for (mode in listOf("light", "dark")) appendLine("    val $mode = Colors(" + colors.map { (k, p) -> "$k = " + color(at("$p.$mode")) }.joinToString() + ")")
            numbers.forEach { (k, p) -> appendLine("    const val $k = ${number(p)}f") }
            appendLine("}")
        })
    }
}

val tokens = tasks.register<Tokens>("tokens") { tokens = rootProject.file("../design/tokens.json") }

android {
    namespace = "org.shelf.phone"
    compileSdk { version = release(37) { minorApiLevel = 2 } }
    defaultConfig {
        applicationId = "org.shelf.phone"
        minSdk = 33
        targetSdk = 36
        versionCode = 1
        versionName = "0.1"
        testInstrumentationRunner = "android.test.InstrumentationTestRunner"
    }
    buildTypes {
        // Unsigned on purpose: release.sh signs it afterwards, so that the key and its password never get near Gradle, its caches and its logs
        release { isMinifyEnabled = true; isShrinkResources = true; isDebuggable = false; proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt")) }
    }
    buildFeatures { compose = true; buildConfig = true }
    compileOptions { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
    packaging { resources.excludes += setOf("META-INF/*.version", "META-INF/**/LICENSE*", "DebugProbesKt.bin", "kotlin-tooling-metadata.json") }
    lint { abortOnError = false }
}

androidComponents { onVariants { it.sources.kotlin?.addGeneratedSourceDirectory(tokens, Tokens::out) } }

dependencies {
    implementation(project(":protocol"))
    implementation(platform(libs.compose.bom))
    implementation(libs.compose.ui)
    implementation(libs.compose.foundation)
    implementation(libs.compose.animation)
    implementation(libs.activity)
    implementation(libs.core)
    implementation(libs.camera.camera2)
    implementation(libs.camera.lifecycle)
    implementation(libs.zxing)
}
