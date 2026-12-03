//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include <android/looper.h>
#include <fcntl.h>
#include <unistd.h>
#include "Dumper.h"

inline int g_ToastPipe[2] = { -1, -1 };
inline ALooper* g_MainLooper = nullptr;
inline jobject g_ToastContext = nullptr;
inline std::mutex g_ToastMutex;
inline std::vector<std::string> g_ToastQueue;
inline bool g_LooperHooked = false;

inline bool ClearJniException(JNIEnv* env) {
    if (env && env->ExceptionCheck()) {
        env->ExceptionClear();
        return true;
    }
    return false;
}

inline int GetApiVersion(JNIEnv* env) {
    jclass buildVersion = env->FindClass("android/os/Build$VERSION");
    jfieldID sdkIntField = env->GetStaticFieldID(buildVersion, "SDK_INT", "I");
    int sdkInt = env->GetStaticIntField(buildVersion, sdkIntField);
    env->DeleteLocalRef(buildVersion);
    return sdkInt;
}

inline void setText(JNIEnv* env, jobject obj, const char* text) {
    if (!obj || !text) return;
    jclass html = env->FindClass("android/text/Html");
    jmethodID fromHtml = env->GetStaticMethodID(html, "fromHtml", "(Ljava/lang/String;)Landroid/text/Spanned;");
    jclass textView = env->FindClass("android/widget/TextView");
    jmethodID setTextId = env->GetMethodID(textView, "setText", "(Ljava/lang/CharSequence;)V");

    jstring jstr = env->NewStringUTF(text);
    jobject spanned = env->CallStaticObjectMethod(html, fromHtml, jstr);
    env->CallVoidMethod(obj, setTextId, spanned);

    env->DeleteLocalRef(spanned);
    env->DeleteLocalRef(jstr);
    env->DeleteLocalRef(textView);
    env->DeleteLocalRef(html);
    ClearJniException(env);
}

inline void MakeToast(JNIEnv* env, jobject thiz, const char* text, int length) {
    if (!env || !thiz || !text) return;
    jstring toastText = env->NewStringUTF(text);
    jclass toastClass = env->FindClass("android/widget/Toast");
    jmethodID toastMethod = env->GetStaticMethodID(toastClass, "makeText", "(Landroid/content/Context;Ljava/lang/CharSequence;I)Landroid/widget/Toast;");
    jobject toastObj = env->CallStaticObjectMethod(toastClass, toastMethod, thiz, toastText, length);
    if (toastObj && !ClearJniException(env)) {
        jmethodID showMethod = env->GetMethodID(toastClass, "show", "()V");
        env->CallVoidMethod(toastObj, showMethod);
    }
    if (toastObj) env->DeleteLocalRef(toastObj);
    env->DeleteLocalRef(toastClass);
    env->DeleteLocalRef(toastText);
    ClearJniException(env);
}

inline int OnMainLooperToastWake(int fd, int, void*) {
    char drain[64];
    while (read(fd, drain, sizeof(drain)) > 0) {}

    std::vector<std::string> batch;
    {
        std::lock_guard<std::mutex> lock(g_ToastMutex);
        batch.swap(g_ToastQueue);
    }
    jobject toastCtx = g_ToastContext ? g_ToastContext : g_AppContext;
    if (batch.empty() || !g_JavaVM || !toastCtx) return 1;

    JNIEnv* env = nullptr;
    bool attached = false;
    int status = g_JavaVM->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (status == JNI_EDETACHED) {
        if (g_JavaVM->AttachCurrentThread(&env, nullptr) != JNI_OK) return 1;
        attached = true;
    } else if (status != JNI_OK) {
        return 1;
    }

    for (const auto& msg : batch) {
        MakeToast(env, toastCtx, msg.c_str(), 1);
    }

    if (attached) {
        g_JavaVM->DetachCurrentThread();
    }
    return 1;
}

inline void FlushPendingToastsOnMainThread(JNIEnv* env, jobject ctx) {
    if (!env || !ctx) return;
    std::vector<std::string> batch;
    {
        std::lock_guard<std::mutex> lock(g_ToastMutex);
        if (g_LooperHooked || g_ToastQueue.empty()) return;
        batch.swap(g_ToastQueue);
    }
    for (const auto& msg : batch) {
        MakeToast(env, ctx, msg.c_str(), 1);
    }
}

inline void InitMainLooperNotifier(JNIEnv* env = nullptr, jobject ctx = nullptr) {
    if (env && ctx && !g_ToastContext) {
        jclass cls = env->FindClass("android/app/Service");
        if (cls && env->IsInstanceOf(ctx, cls)) {
            g_ToastContext = env->NewGlobalRef(ctx);
        }
        if (cls) env->DeleteLocalRef(cls);
        ClearJniException(env);
    }

    std::lock_guard<std::mutex> lock(g_ToastMutex);
    if (g_LooperHooked) return;
    ALooper* looper = ALooper_forThread();
    if (!looper) {
        return;
    }
    if (g_ToastPipe[0] < 0) {
        if (pipe(g_ToastPipe) != 0) return;
        fcntl(g_ToastPipe[0], F_SETFL, O_NONBLOCK);
        fcntl(g_ToastPipe[1], F_SETFL, O_NONBLOCK);
    }
    if (ALooper_addFd(looper, g_ToastPipe[0], ALOOPER_POLL_CALLBACK, ALOOPER_EVENT_INPUT, OnMainLooperToastWake, nullptr) == 1) {
        g_MainLooper = looper;
        g_LooperHooked = true;
    }
}

inline void PostMainThreadToast(const std::string& message) {
    if (message.empty()) return;
    ALooper* looperToWake = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_ToastMutex);
        g_ToastQueue.push_back(message);
        if (g_LooperHooked && g_ToastPipe[1] >= 0) {
            const char sig = 1;
            (void)write(g_ToastPipe[1], &sig, 1);
            looperToWake = g_MainLooper;
        }
    }
    if (looperToWake) {
        ALooper_wake(looperToWake);
    }
}

inline void startService(JNIEnv* env, jobject ctx, const char* className) {
    jclass nativeCtx = env->GetObjectClass(ctx);
    jclass intentClass = env->FindClass("android/content/Intent");
    jclass targetClass = env->FindClass(className);
    jmethodID newIntent = env->GetMethodID(intentClass, "<init>", "(Landroid/content/Context;Ljava/lang/Class;)V");
    jobject intent = env->NewObject(intentClass, newIntent, ctx, targetClass);
    jmethodID startSvc = env->GetMethodID(nativeCtx, "startService", "(Landroid/content/Intent;)Landroid/content/ComponentName;");
    jobject comp = env->CallObjectMethod(ctx, startSvc, intent);

    if (comp) env->DeleteLocalRef(comp);
    env->DeleteLocalRef(intent);
    env->DeleteLocalRef(targetClass);
    env->DeleteLocalRef(intentClass);
    env->DeleteLocalRef(nativeCtx);
    ClearJniException(env);
}

inline void startActivityPermission(JNIEnv* env, jobject ctx) {
    jclass nativeCtx = env->GetObjectClass(ctx);
    jmethodID startActivity = env->GetMethodID(nativeCtx, "startActivity", "(Landroid/content/Intent;)V");
    jmethodID getPkg = env->GetMethodID(nativeCtx, "getPackageName", "()Ljava/lang/String;");
    jstring pkgName = static_cast<jstring>(env->CallObjectMethod(ctx, getPkg));
    const char* pkg = env->GetStringUTFChars(pkgName, nullptr);
    std::string pkgUri = std::string("package:") + (pkg ? pkg : "");
    env->ReleaseStringUTFChars(pkgName, pkg);

    jclass uriClass = env->FindClass("android/net/Uri");
    jmethodID parseMethod = env->GetStaticMethodID(uriClass, "parse", "(Ljava/lang/String;)Landroid/net/Uri;");
    jstring jUriStr = env->NewStringUTF(pkgUri.c_str());
    jobject uriObj = env->CallStaticObjectMethod(uriClass, parseMethod, jUriStr);

    jclass intentClass = env->FindClass("android/content/Intent");
    jmethodID newIntent = env->GetMethodID(intentClass, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V");
    jstring jAction = env->NewStringUTF("android.settings.action.MANAGE_OVERLAY_PERMISSION");
    jobject intent = env->NewObject(intentClass, newIntent, jAction, uriObj);
    jmethodID addFlags = env->GetMethodID(intentClass, "addFlags", "(I)Landroid/content/Intent;");
    jobject flaggedIntent = env->CallObjectMethod(intent, addFlags, static_cast<jint>(0x10000000));
    if (flaggedIntent) env->DeleteLocalRef(flaggedIntent);

    env->CallVoidMethod(ctx, startActivity, intent);

    env->DeleteLocalRef(intent);
    env->DeleteLocalRef(jAction);
    env->DeleteLocalRef(intentClass);
    env->DeleteLocalRef(uriObj);
    env->DeleteLocalRef(jUriStr);
    env->DeleteLocalRef(uriClass);
    env->DeleteLocalRef(pkgName);
    env->DeleteLocalRef(nativeCtx);
    ClearJniException(env);
}

inline bool TryCreateWritableDir(const std::string& path) {
    if (path.empty()) return false;
    std::error_code ec;
    fs::create_directories(path, ec);
    if (!fs::exists(path, ec)) {
        return false;
    }
    std::string probe = path + "/.probe";
    FILE* f = std::fopen(probe.c_str(), "wb");
    if (!f) {
        return false;
    }
    std::fclose(f);
    std::remove(probe.c_str());
    return true;
}

inline bool EnsureDumpDirectory() {
    if (Menu.DumpLocation.empty()) return false;
    std::error_code ec;
    if (!fs::exists(Menu.DumpLocation, ec)) {
        fs::create_directories(Menu.DumpLocation, ec);
    }
    return fs::exists(Menu.DumpLocation, ec);
}

inline std::string QueryJavaFilePath(JNIEnv* env, jobject fileObj) {
    if (!fileObj) return "";
    jclass fileClass = env->GetObjectClass(fileObj);
    jmethodID getPathMethod = env->GetMethodID(fileClass, "getAbsolutePath", "()Ljava/lang/String;");
    jstring pathStr = static_cast<jstring>(env->CallObjectMethod(fileObj, getPathMethod));
    std::string result;
    if (pathStr && !ClearJniException(env)) {
        const char* pathChars = env->GetStringUTFChars(pathStr, nullptr);
        if (pathChars && *pathChars) result = pathChars;
        env->ReleaseStringUTFChars(pathStr, pathChars);
        env->DeleteLocalRef(pathStr);
    }
    env->DeleteLocalRef(fileClass);
    return result;
}

inline void SetDumpLocation(JNIEnv* env, jobject ctx) {
    if (!env || !ctx) return;
    InitMainLooperNotifier(env, ctx);

    jclass contextClass = env->GetObjectClass(ctx);
    if (!g_AppContext) {
        jmethodID getAppCtx = env->GetMethodID(contextClass, "getApplicationContext", "()Landroid/content/Context;");
        jobject appCtx = getAppCtx ? env->CallObjectMethod(ctx, getAppCtx) : nullptr;
        ClearJniException(env);
        g_AppContext = env->NewGlobalRef(appCtx ? appCtx : ctx);
        if (appCtx) env->DeleteLocalRef(appCtx);
    }

    jmethodID getPkg = env->GetMethodID(contextClass, "getPackageName", "()Ljava/lang/String;");
    if (getPkg) {
        jstring pkgStr = static_cast<jstring>(env->CallObjectMethod(ctx, getPkg));
        if (pkgStr && !ClearJniException(env)) {
            const char* pkgChars = env->GetStringUTFChars(pkgStr, nullptr);
            if (pkgChars && *pkgChars) {
                Memory.GameName = pkgChars;
            }
            env->ReleaseStringUTFChars(pkgStr, pkgChars);
            env->DeleteLocalRef(pkgStr);
        }
    }
    if (Memory.GameName.empty()) Memory.GameName = "UnrealGame";

    std::vector<std::string> roots;
    jmethodID getExtFilesDir = env->GetMethodID(contextClass, "getExternalFilesDir", "(Ljava/lang/String;)Ljava/io/File;");
    if (getExtFilesDir) {
        jobject extObj = env->CallObjectMethod(ctx, getExtFilesDir, nullptr);
        if (extObj && !ClearJniException(env)) {
            std::string p = QueryJavaFilePath(env, extObj);
            if (!p.empty()) roots.push_back(p);
            env->DeleteLocalRef(extObj);
        }
        ClearJniException(env);
    }

    jmethodID getFilesDir = env->GetMethodID(contextClass, "getFilesDir", "()Ljava/io/File;");
    if (getFilesDir) {
        jobject intObj = env->CallObjectMethod(ctx, getFilesDir);
        if (intObj && !ClearJniException(env)) {
            std::string p = QueryJavaFilePath(env, intObj);
            if (!p.empty()) roots.push_back(p);
            env->DeleteLocalRef(intObj);
        }
        ClearJniException(env);
    }

    env->DeleteLocalRef(contextClass);

    for (const std::string& root : roots) {
        std::string base = root + "/Dumped";
        std::string full = base + "/" + Memory.GameName;
        if (TryCreateWritableDir(full)) {
            Menu.BaseDumpDir = base;
            Menu.DumpLocation = full;
            return;
        }
    }
}

inline bool StreamFileToJavaOutput(JNIEnv* env, const fs::path& srcPath, jobject outStream, jmethodID writeMethod, jbyteArray jBuf, size_t bufCap) {
    FILE* f = std::fopen(srcPath.string().c_str(), "rb");
    if (!f) return false;
    std::vector<uint8_t> chunk(bufCap);
    bool ok = true;
    while (true) {
        size_t n = std::fread(chunk.data(), 1, bufCap, f);
        if (n == 0) break;
        env->SetByteArrayRegion(jBuf, 0, static_cast<jsize>(n), reinterpret_cast<const jbyte*>(chunk.data()));
        env->CallVoidMethod(outStream, writeMethod, jBuf, static_cast<jint>(0), static_cast<jint>(n));
        if (ClearJniException(env)) {
            ok = false;
            break;
        }
    }
    std::fclose(f);
    return ok;
}

inline bool WriteSdkDirectoryToZip(
    JNIEnv* env,
    const fs::path& sdkDir,
    jobject outStream,
    jclass zipOutCls,
    jmethodID zipCtor,
    jmethodID zipPutEntry,
    jmethodID zipCloseEntry,
    jmethodID zipFinish,
    jmethodID zipClose,
    jclass zipEntryCls,
    jmethodID zipEntryCtor,
    jmethodID outWrite,
    jbyteArray jBuf,
    size_t bufCap) {
    jobject zos = env->NewObject(zipOutCls, zipCtor, outStream);
    bool ok = (zos != nullptr && !ClearJniException(env));
    if (ok) {
        std::error_code ec;
        for (const auto& entry : fs::recursive_directory_iterator(sdkDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (env->PushLocalFrame(16) == 0) {
                std::string rel = fs::relative(entry.path(), sdkDir, ec).generic_string();
                jstring jEntryName = env->NewStringUTF(("SDK/" + rel).c_str());
                jobject zipEntry = env->NewObject(zipEntryCls, zipEntryCtor, jEntryName);
                env->CallVoidMethod(zos, zipPutEntry, zipEntry);
                if (!ClearJniException(env)) {
                    if (!StreamFileToJavaOutput(env, entry.path(), zos, outWrite, jBuf, bufCap)) {
                        ok = false;
                    }
                    env->CallVoidMethod(zos, zipCloseEntry);
                    ClearJniException(env);
                } else {
                    ok = false;
                }
                env->PopLocalFrame(nullptr);
            }
            if (!ok) break;
        }
        env->CallVoidMethod(zos, zipFinish);
        ClearJniException(env);
        env->CallVoidMethod(zos, zipClose);
        ClearJniException(env);
    }
    if (zos) env->DeleteLocalRef(zos);
    return ok;
}

inline void CleanupEmptyDumpDirs(const std::string& dumpDir) {
    std::error_code ec;
    if (!dumpDir.empty() && fs::exists(dumpDir, ec) && fs::is_directory(dumpDir, ec) && fs::is_empty(dumpDir, ec)) {
        fs::remove(dumpDir, ec);
    }
    if (!Menu.BaseDumpDir.empty() && fs::exists(Menu.BaseDumpDir, ec) && fs::is_directory(Menu.BaseDumpDir, ec) && fs::is_empty(Menu.BaseDumpDir, ec)) {
        fs::remove(Menu.BaseDumpDir, ec);
    }
}

inline bool ExportToDownloadsImpl(JNIEnv* env, jobject ctx, const std::string& dumpDir, const std::string& gameName, std::string& outSummary) {
    outSummary.clear();
    if (!env || !ctx || dumpDir.empty()) return false;

    std::error_code ec;
    if (!fs::exists(dumpDir, ec) || !fs::is_directory(dumpDir, ec)) {
        outSummary = "No files to export";
        return false;
    }

    std::vector<fs::path> topFiles;
    for (const auto& entry : fs::directory_iterator(dumpDir, ec)) {
        if (entry.is_regular_file(ec)) {
            topFiles.push_back(entry.path());
        }
    }
    fs::path sdkDir = fs::path(dumpDir) / "SDK";
    bool hasSdk = false;
    if (fs::exists(sdkDir, ec) && fs::is_directory(sdkDir, ec)) {
        for (const auto& entry : fs::recursive_directory_iterator(sdkDir, ec)) {
            if (entry.is_regular_file(ec)) {
                hasSdk = true;
                break;
            }
        }
    }
    if (topFiles.empty() && !hasSdk) {
        outSummary = "No files to export";
        return false;
    }

    std::string safeGame = gameName.empty() ? "UnrealGame" : gameName;
    for (char& ch : safeGame) {
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-')) {
            ch = '_';
        }
    }

    int sdkVer = GetApiVersion(env);
    const size_t kBufSize = 262144;
    jbyteArray jBuf = env->NewByteArray(static_cast<jsize>(kBufSize));

    jclass outStreamCls = env->FindClass("java/io/OutputStream");
    jmethodID outWrite = env->GetMethodID(outStreamCls, "write", "([BII)V");
    jmethodID outFlush = env->GetMethodID(outStreamCls, "flush", "()V");
    jmethodID outClose = env->GetMethodID(outStreamCls, "close", "()V");

    jclass zipOutCls = env->FindClass("java/util/zip/ZipOutputStream");
    jmethodID zipCtor = env->GetMethodID(zipOutCls, "<init>", "(Ljava/io/OutputStream;)V");
    jmethodID zipPutEntry = env->GetMethodID(zipOutCls, "putNextEntry", "(Ljava/util/zip/ZipEntry;)V");
    jmethodID zipCloseEntry = env->GetMethodID(zipOutCls, "closeEntry", "()V");
    jmethodID zipFinish = env->GetMethodID(zipOutCls, "finish", "()V");
    jmethodID zipClose = env->GetMethodID(zipOutCls, "close", "()V");
    jclass zipEntryCls = env->FindClass("java/util/zip/ZipEntry");
    jmethodID zipEntryCtor = env->GetMethodID(zipEntryCls, "<init>", "(Ljava/lang/String;)V");

    int exportedFiles = 0;
    bool exportedZip = false;
    std::string relFolder = "Download/UE4-Mobile-Dumper/" + safeGame;

    if (sdkVer >= 29) {
        jclass ctxCls = env->GetObjectClass(ctx);
        jmethodID getRes = env->GetMethodID(ctxCls, "getContentResolver", "()Landroid/content/ContentResolver;");
        jobject resolver = env->CallObjectMethod(ctx, getRes);

        jclass resCls = env->GetObjectClass(resolver);
        jmethodID resDelete = env->GetMethodID(resCls, "delete", "(Landroid/net/Uri;Ljava/lang/String;[Ljava/lang/String;)I");
        jmethodID resInsert = env->GetMethodID(resCls, "insert", "(Landroid/net/Uri;Landroid/content/ContentValues;)Landroid/net/Uri;");
        jmethodID resOpenOut = env->GetMethodID(resCls, "openOutputStream", "(Landroid/net/Uri;)Ljava/io/OutputStream;");
        jmethodID resUpdate = env->GetMethodID(resCls, "update", "(Landroid/net/Uri;Landroid/content/ContentValues;Ljava/lang/String;[Ljava/lang/String;)I");

        jclass dlCls = env->FindClass("android/provider/MediaStore$Downloads");
        jfieldID extUriFld = env->GetStaticFieldID(dlCls, "EXTERNAL_CONTENT_URI", "Landroid/net/Uri;");
        jobject dlCollection = env->GetStaticObjectField(dlCls, extUriFld);

        jclass cvCls = env->FindClass("android/content/ContentValues");
        jmethodID cvCtor = env->GetMethodID(cvCls, "<init>", "()V");
        jmethodID cvPutStr = env->GetMethodID(cvCls, "put", "(Ljava/lang/String;Ljava/lang/String;)V");
        jmethodID cvPutInt = env->GetMethodID(cvCls, "put", "(Ljava/lang/String;Ljava/lang/Integer;)V");

        jclass intCls = env->FindClass("java/lang/Integer");
        jmethodID intValOf = env->GetStaticMethodID(intCls, "valueOf", "(I)Ljava/lang/Integer;");
        jobject intZero = env->CallStaticObjectMethod(intCls, intValOf, static_cast<jint>(0));
        jobject intOne = env->CallStaticObjectMethod(intCls, intValOf, static_cast<jint>(1));

        jclass strCls = env->FindClass("java/lang/String");
        jstring kDispName = env->NewStringUTF("_display_name");
        jstring kMimeType = env->NewStringUTF("mime_type");
        jstring kRelPath = env->NewStringUTF("relative_path");
        jstring kPending = env->NewStringUTF("is_pending");
        jstring jWhere = env->NewStringUTF("_display_name = ? AND relative_path = ?");
        jstring jRel = env->NewStringUTF(relFolder.c_str());
        jstring jRelSlash = env->NewStringUTF((relFolder + "/").c_str());

        auto beginMediaItem = [&](const std::string& name, const std::string& mime, jobject& outUri, jobject& outStream) -> bool {
            outUri = nullptr;
            outStream = nullptr;
            jstring jName = env->NewStringUTF(name.c_str());
            jstring jMime = env->NewStringUTF(mime.c_str());

            jobjectArray args = env->NewObjectArray(2, strCls, nullptr);
            env->SetObjectArrayElement(args, 0, jName);
            env->SetObjectArrayElement(args, 1, jRelSlash);
            env->CallIntMethod(resolver, resDelete, dlCollection, jWhere, args);
            ClearJniException(env);
            env->DeleteLocalRef(args);

            jobject cv = env->NewObject(cvCls, cvCtor);
            env->CallVoidMethod(cv, cvPutStr, kDispName, jName);
            env->CallVoidMethod(cv, cvPutStr, kMimeType, jMime);
            env->CallVoidMethod(cv, cvPutStr, kRelPath, jRel);
            env->CallVoidMethod(cv, cvPutInt, kPending, intOne);

            outUri = env->CallObjectMethod(resolver, resInsert, dlCollection, cv);
            bool inserted = (outUri != nullptr && !ClearJniException(env));
            if (inserted) {
                outStream = env->CallObjectMethod(resolver, resOpenOut, outUri);
                if (!outStream || ClearJniException(env)) {
                    env->CallIntMethod(resolver, resDelete, outUri, nullptr, nullptr);
                    ClearJniException(env);
                    env->DeleteLocalRef(outUri);
                    outUri = nullptr;
                    inserted = false;
                }
            }
            env->DeleteLocalRef(cv);
            env->DeleteLocalRef(jMime);
            env->DeleteLocalRef(jName);
            return inserted;
        };

        auto finishMediaItem = [&](jobject uri, bool ok) {
            if (!uri) return;
            if (ok) {
                jobject cvDone = env->NewObject(cvCls, cvCtor);
                env->CallVoidMethod(cvDone, cvPutInt, kPending, intZero);
                env->CallIntMethod(resolver, resUpdate, uri, cvDone, nullptr, nullptr);
                ClearJniException(env);
                env->DeleteLocalRef(cvDone);
            } else {
                env->CallIntMethod(resolver, resDelete, uri, nullptr, nullptr);
                ClearJniException(env);
            }
            env->DeleteLocalRef(uri);
        };

        for (const auto& filePath : topFiles) {
            std::string name = filePath.filename().string();
            std::string mime = (filePath.extension() == ".txt") ? "text/plain" : "application/octet-stream";
            jobject uri = nullptr, os = nullptr;
            if (!beginMediaItem(name, mime, uri, os)) continue;
            bool ok = StreamFileToJavaOutput(env, filePath, os, outWrite, jBuf, kBufSize);
            if (ok) {
                env->CallVoidMethod(os, outFlush);
                ClearJniException(env);
            }
            env->CallVoidMethod(os, outClose);
            ClearJniException(env);
            env->DeleteLocalRef(os);
            finishMediaItem(uri, ok);
            if (ok) {
                exportedFiles++;
                fs::remove(filePath, ec);
            }
        }

        if (hasSdk) {
            jobject uri = nullptr, os = nullptr;
            if (beginMediaItem(safeGame + "_SDK.zip", "application/zip", uri, os)) {
                bool ok = WriteSdkDirectoryToZip(
                    env, sdkDir, os,
                    zipOutCls, zipCtor, zipPutEntry, zipCloseEntry, zipFinish, zipClose,
                    zipEntryCls, zipEntryCtor, outWrite, jBuf, kBufSize);
                env->DeleteLocalRef(os);
                finishMediaItem(uri, ok);
                exportedZip = ok;
                if (ok) {
                    fs::remove_all(sdkDir, ec);
                }
            }
        }

        env->DeleteLocalRef(jRelSlash);
        env->DeleteLocalRef(jRel);
        env->DeleteLocalRef(jWhere);
        env->DeleteLocalRef(kPending);
        env->DeleteLocalRef(kRelPath);
        env->DeleteLocalRef(kMimeType);
        env->DeleteLocalRef(kDispName);
        env->DeleteLocalRef(strCls);
        env->DeleteLocalRef(intOne);
        env->DeleteLocalRef(intZero);
        env->DeleteLocalRef(intCls);
        env->DeleteLocalRef(cvCls);
        env->DeleteLocalRef(dlCollection);
        env->DeleteLocalRef(dlCls);
        env->DeleteLocalRef(resCls);
        env->DeleteLocalRef(resolver);
        env->DeleteLocalRef(ctxCls);
    } else {
        jclass envCls = env->FindClass("android/os/Environment");
        jfieldID dlField = env->GetStaticFieldID(envCls, "DIRECTORY_DOWNLOADS", "Ljava/lang/String;");
        jstring jDlStr = static_cast<jstring>(env->GetStaticObjectField(envCls, dlField));
        jmethodID getPubDir = env->GetStaticMethodID(envCls, "getExternalStoragePublicDirectory", "(Ljava/lang/String;)Ljava/io/File;");
        jobject dlDirObj = env->CallStaticObjectMethod(envCls, getPubDir, jDlStr);
        std::string pubDl = QueryJavaFilePath(env, dlDirObj);
        if (dlDirObj) env->DeleteLocalRef(dlDirObj);
        if (jDlStr) env->DeleteLocalRef(jDlStr);
        env->DeleteLocalRef(envCls);
        ClearJniException(env);

        if (!pubDl.empty()) {
            std::string dstDir = pubDl + "/UE4-Mobile-Dumper/" + safeGame;
            if (TryCreateWritableDir(dstDir)) {
                for (const auto& filePath : topFiles) {
                    fs::path dst = fs::path(dstDir) / filePath.filename();
                    fs::copy_file(filePath, dst, fs::copy_options::overwrite_existing, ec);
                    if (!ec) {
                        exportedFiles++;
                        fs::remove(filePath, ec);
                    }
                }
                if (hasSdk) {
                    std::string zipPath = dstDir + "/" + safeGame + "_SDK.zip";
                    jclass fosCls = env->FindClass("java/io/FileOutputStream");
                    jmethodID fosCtor = env->GetMethodID(fosCls, "<init>", "(Ljava/lang/String;)V");
                    jstring jZipPath = env->NewStringUTF(zipPath.c_str());
                    jobject fos = env->NewObject(fosCls, fosCtor, jZipPath);
                    if (fos && !ClearJniException(env)) {
                        bool ok = WriteSdkDirectoryToZip(
                            env, sdkDir, fos,
                            zipOutCls, zipCtor, zipPutEntry, zipCloseEntry, zipFinish, zipClose,
                            zipEntryCls, zipEntryCtor, outWrite, jBuf, kBufSize);
                        env->DeleteLocalRef(fos);
                        exportedZip = ok;
                        if (ok) {
                            fs::remove_all(sdkDir, ec);
                        }
                    }
                    env->DeleteLocalRef(jZipPath);
                    env->DeleteLocalRef(fosCls);
                }
            }
        }
    }

    env->DeleteLocalRef(zipEntryCls);
    env->DeleteLocalRef(zipOutCls);
    env->DeleteLocalRef(outStreamCls);
    env->DeleteLocalRef(jBuf);
    ClearJniException(env);

    CleanupEmptyDumpDirs(dumpDir);

    if (exportedFiles == 0 && !exportedZip) {
        outSummary = "Saved locally";
        return false;
    }
    outSummary = "Exported to " + relFolder + " (" + std::to_string(exportedFiles) + " files" + (exportedZip ? " + SDK.zip" : "") + ")";
    return true;
}

inline bool ExportAllDumpsToDownloads(std::string& outSummary) {
    if (!g_JavaVM || !g_AppContext || Menu.DumpLocation.empty()) return false;
    JNIEnv* env = nullptr;
    bool attached = false;
    int status = g_JavaVM->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (status == JNI_EDETACHED) {
        if (g_JavaVM->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    } else if (status != JNI_OK) {
        return false;
    }

    bool ok = ExportToDownloadsImpl(env, g_AppContext, Menu.DumpLocation, Memory.GameName, outSummary);

    if (attached) {
        g_JavaVM->DetachCurrentThread();
    }
    return ok;
}

inline void NotifyDumpStatus(const std::string& message, bool exportDownloads) {
    std::string finalMsg = message;
    if (exportDownloads) {
        std::string exportInfo;
        if (ExportAllDumpsToDownloads(exportInfo) && !exportInfo.empty()) {
            finalMsg = message.empty() ? exportInfo : (message + " | " + exportInfo);
        } else if (!exportInfo.empty() && message.empty()) {
            finalMsg = exportInfo;
        }
    }
    if (!finalMsg.empty()) {
        PostMainThreadToast(finalMsg);
    }
}

inline void CheckPermissionStartOverlay(JNIEnv* env, jobject ctx) {
    SetDumpLocation(env, ctx);
    int sdkVer = GetApiVersion(env);
    if (sdkVer >= 23) {
        jclass settings = env->FindClass("android/provider/Settings");
        jmethodID canDraw = env->GetStaticMethodID(settings, "canDrawOverlays", "(Landroid/content/Context;)Z");
        jboolean allowed = env->CallStaticBooleanMethod(settings, canDraw, ctx);
        env->DeleteLocalRef(settings);
        if (!allowed) {
            MakeToast(env, ctx, "Please Give Overlay Permission to start Mod Menu", 1);
            startActivityPermission(env, ctx);
            sleep(1);
            _exit(0);
        }
    }
    sleep(1);
    MakeToast(env, ctx, "Made By Ascarre", 1);
    startService(env, ctx, "com/bizzra/dumper/FloatingService");
}
