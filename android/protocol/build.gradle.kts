// The protocol of docs/phone.md without anything of Android's, so that its tests run on a PC
plugins { alias(libs.plugins.jvm) }

kotlin { jvmToolchain(17) }

// the one schema, apps/phone/protocol.json, goes into the app as it is
sourceSets.main { resources { srcDir("../../apps/phone"); include("protocol.json") } }
sourceSets.test { resources { srcDir("../../apps/phone/tests"); include("vectors.json") } }

dependencies { testImplementation(libs.junit) }
