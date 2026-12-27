import org.gradle.api.artifacts.result.ResolvedDependencyResult

plugins {
    alias(libs.plugins.android.library)
}

android {
    namespace = "ca.mpreg.imagedecoder"
    compileSdk = 37

    defaultConfig {
        minSdk = 24
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"

        externalNativeBuild {
            cmake {
                targets("ep_imagedecoder_jni")
                arguments += "-DIMAGEDECODER_FETCH_PREBUILT_DEPS=ON"
            }
        }

        // Applied to the consuming app, whose R8 run is what would otherwise
        // strip the members only native code names.
        consumerProguardFiles("consumer-rules.pro")
    }

    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = "3.22.1"
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }


    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_11
        targetCompatibility = JavaVersion.VERSION_11
    }
}

dependencies {
    androidTestImplementation("androidx.test:runner:1.7.0")
    androidTestImplementation("androidx.test.ext:junit:1.3.0")
}

// GitHub releases have no Maven metadata. Ship the AAR's resolved runtime
// dependencies in the descriptor so consumers can use the same coordinate.
tasks.register("writeIvyDescriptor") {
    val artifactVersion = providers.exec {
        workingDir(rootProject.projectDir.parentFile)
        // Git for Windows supplies a Bash that understands its worktree paths and line endings.
        commandLine("git", "-c", "alias.fork-version=!bash scripts/version.sh", "fork-version")
    }.standardOutput.asText.get().trim().removePrefix("v")
    val runtime = configurations.named("releaseRuntimeClasspath")
        .flatMap { it.incoming.resolutionResult.rootComponent }
    val descriptor = layout.buildDirectory.file("outputs/ivy/ivy-$artifactVersion.xml")
    inputs.property("version", artifactVersion)
    val resolved = runtime.map { root ->
        root.dependencies
            .filterIsInstance<ResolvedDependencyResult>()
            .mapNotNull { it.selected.moduleVersion }
            .distinctBy { "${it.group}:${it.name}" }
            .sortedBy { "${it.group}:${it.name}" }
            .joinToString("\n") {
                """        <dependency org="${it.group}" name="${it.name}" rev="${it.version}" conf="default->default"/>"""
            }
    }
    inputs.property("dependencies", resolved)
    outputs.file(descriptor)
    doLast {
        val dependencies = resolved.get()
        descriptor.get().asFile.apply { parentFile.mkdirs() }.writeText(
            """
            |<?xml version="1.0" encoding="UTF-8"?>
            |<ivy-module version="2.0">
            |    <info organisation="ca.mpreg" module="imagedecoder" revision="$artifactVersion"/>
            |    <configurations>
            |        <conf name="default"/>
            |    </configurations>
            |    <publications>
            |        <artifact name="imagedecoder" type="aar" ext="aar" conf="default"/>
            |    </publications>
            |    <dependencies>
            |$dependencies
            |    </dependencies>
            |</ivy-module>
            |""".trimMargin()
        )
    }
}
