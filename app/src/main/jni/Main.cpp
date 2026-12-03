//
// Created by Ascarre on 03-12-2026.
//

#include "Main.h"

extern "C" {

JNIEXPORT void JNICALL
Java_com_bizzra_dumper_DumperCore_CheckOverlayPermission(JNIEnv* env, jclass clazz, jobject context) {
    (void)clazz;
    EnsureWorkerRunning();
    CheckPermissionStartOverlay(env, context);
}

JNIEXPORT void JNICALL
Java_com_bizzra_dumper_FloatingService_Title(JNIEnv* env, jobject thiz, jobject text_view) {
    EnsureWorkerRunning();
    InitMainLooperNotifier(env, thiz);
    if (Menu.DumpLocation.empty()) SetDumpLocation(env, thiz);
    setText(env, text_view, Menu.MenuName);
}

JNIEXPORT void JNICALL
Java_com_bizzra_dumper_FloatingService_SubTitle(JNIEnv* env, jobject thiz, jobject text_view) {
    (void)thiz;
    setText(env, text_view, Menu.Credits);
}

JNIEXPORT jstring JNICALL
Java_com_bizzra_dumper_FloatingService_Icon(JNIEnv* env, jobject thiz) {
    (void)thiz;
    return env->NewStringUTF("https://i.imgur.com/JywgRaP.png");
}

JNIEXPORT jobjectArray JNICALL
Java_com_bizzra_dumper_FloatingService_GetFeatureList(JNIEnv* env, jobject thiz) {
    EnsureWorkerRunning();
    InitMainLooperNotifier(env, thiz);
    if (Menu.DumpLocation.empty()) SetDumpLocation(env, thiz);
    const char* features[] = {
        "Category_Library Dump Options",
        "Toggle_Fast Lib",
        "Toggle_Rebuilt Lib",
        "Button_Dump Lib",
        "Category_Offsets",
        "Button_Re-Scan Offsets",
        "Category_Dump Options",
        "Button_Dump Strings",
        "Button_Dump Objects",
        "Button_Dump SDK TXT",
        "Button_Dump SDKW TXT",
        "Button_Dump Actors",
        "Button_Dump Bones",
        "Button_Dump Internal C++ SDK",
        "Button_Dump All",
        "Button_Export to Downloads"
    };

    int total = static_cast<int>(sizeof(features) / sizeof(features[0]));
    jclass strCls = env->FindClass("java/lang/String");
    jstring empty = env->NewStringUTF("");
    jobjectArray ret = env->NewObjectArray(total, strCls, empty);

    for (int i = 0; i < total; i++) {
        jstring item = env->NewStringUTF(features[i]);
        env->SetObjectArrayElement(ret, i, item);
        env->DeleteLocalRef(item);
    }

    env->DeleteLocalRef(empty);
    env->DeleteLocalRef(strCls);
    return ret;
}

JNIEXPORT void JNICALL
Java_com_bizzra_dumper_MenuChanges_Changes(JNIEnv* env, jobject thiz, jobject context, jint f_num, jstring f_name, jint value, jboolean boolean, jstring str) {
    (void)thiz;
    (void)f_name;
    (void)value;
    (void)str;
    InitMainLooperNotifier(env, context);
    if (Menu.DumpLocation.empty() && context) SetDumpLocation(env, context);
    FlushPendingToastsOnMainThread(env, context);

    switch (f_num) {
        case 0: isFastDump = boolean; break;
        case 1: isRebuiltLibDump = boolean; break;
        case 2: MakeToast(env, context, "Dumping lib...", 0); EnqueueDumpTask(DumpTask::DumpLib); break;
        case 3: MakeToast(env, context, "Scanning offsets...", 0); EnqueueDumpTask(DumpTask::ScanOffsets); break;
        case 4: MakeToast(env, context, "Dumping Strings...", 0); EnqueueDumpTask(DumpTask::DumpStrings); break;
        case 5: MakeToast(env, context, "Dumping Objects...", 0); EnqueueDumpTask(DumpTask::DumpObjects); break;
        case 6: MakeToast(env, context, "Dumping SDK.txt...", 0); EnqueueDumpTask(DumpTask::DumpSDK); break;
        case 7: MakeToast(env, context, "Dumping SDKW.txt...", 0); EnqueueDumpTask(DumpTask::DumpSDKW); break;
        case 8: MakeToast(env, context, "Dumping Actors...", 0); EnqueueDumpTask(DumpTask::DumpActors); break;
        case 9: MakeToast(env, context, "Dumping Bones...", 0); EnqueueDumpTask(DumpTask::DumpBones); break;
        case 10: MakeToast(env, context, "Generating Internal C++ SDK...", 0); EnqueueDumpTask(DumpTask::DumpInternalSDK); break;
        case 11: MakeToast(env, context, "Dumping All...", 0); EnqueueDumpTask(DumpTask::DumpAll); break;
        case 12: MakeToast(env, context, "Exporting to Downloads...", 0); EnqueueDumpTask(DumpTask::ExportDownloads); break;
    }
}

JNIEXPORT void JNICALL
Java_com_bizzra_dumper_FloatingService_CloseThreads(JNIEnv* env, jobject clazz) {
    (void)env;
    (void)clazz;
    Menu.isRunning = false;
    g_TaskCv.notify_all();
}

}

jint JNI_OnLoad(JavaVM* vm, void* reserved) {
    (void)reserved;
    g_JavaVM = vm;
    Menu.MenuName = "Android UE Dumper";
    Menu.Credits = "Made by Ascarre";

    return JNI_VERSION_1_6;
}

void JNI_OnUnload(JavaVM* vm, void* reserved) {
    (void)vm;
    (void)reserved;
    Menu.isRunning = false;
    g_TaskCv.notify_all();
}
