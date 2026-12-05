# Isolate and obfuscate all non-entrypoint classes (including bundled kotlin.* runtime)
-repackageclasses 'com.bizzra.dumper.core'
-allowaccessmodification
-overloadaggressively

# Strip Kotlin runtime null-check intrinsics cleanly
-processkotlinnullchecks remove

# Preserve AndroidManifest components
-keep class com.bizzra.dumper.MainActivity {
    public <init>();
    protected void onCreate(android.os.Bundle);
}

# Preserve Smali hook entry point and its JNI native call
-keep class com.bizzra.dumper.DumperCore {
    public static final com.bizzra.dumper.DumperCore INSTANCE;
    public static void Start(android.content.Context);
    native <methods>;
}

# Preserve FloatingService (launched via JNI FindClass + startService) and its JNI natives
-keep class com.bizzra.dumper.FloatingService {
    public <init>();
    native <methods>;
}

# Preserve MenuChanges JNI native callback
-keep class com.bizzra.dumper.MenuChanges {
    native <methods>;
}

# Protect all JNI native method signatures from stripping or renaming
-keepclasseswithmembernames,includedescriptorclasses class com.bizzra.dumper.** {
    native <methods>;
}
