# UE Mobile Dumper

UE Mobile Dumper is a lightweight runtime dumper for Unreal Engine (UE4/UE5) Android games. It requires **no root access** and operates directly inside the target game process via APK injection with a floating overlay menu.

---

## Features

- **No Root Required**: Runs in-process inside the injected APK via an overlay window (`FloatingService`).
- **Auto Offset Finder**: Automatically detects `libUnreal.so` / `libUE4.so` and scans `GNames` / `FNamePool` (UE4 <4.23 & 4.23+/UE5), `GUObjectArray`, `UStruct` / `UField` / `FField` / `UProperty` layouts, `GWorld`, and `ProcessEvent`.
- **Internal C++ SDK Generator**: Generates structured Dumper-7 style package C++ headers (`SDK/`) and packages them into `<package>_SDK.zip`.
- **ELF Library Dumper & Rebuilder**: Dumps loaded `libUE4.so` / `libUnreal.so` memory (Fast or Full mode) and rebuilds 32-bit/64-bit ELF sections, symbols, and relocations (`ElfFixer`).
- **Text & Reflection Dumps**:
  - `OffsetsDump.txt` — Resolved engine offsets
  - `FNameStrings.txt` — Dumped `FNamePool` / `TNameEntryArray` strings
  - `Objects.txt` — Full `GUObjectArray` dump
  - `SDK.txt` / `SDKW.txt` — Class/Struct dumps from `GUObjectArray` / `GWorld`
  - `ActorsDump.txt` — Active `UWorld` level actors
  - `BonesDump.txt` — Universal skeleton bones and sockets
- **Android 10–16 Scoped Storage Export & Cleanup**: Automatically exports dumped files and `<package>_SDK.zip` to `Download/UE4-Mobile-Dumper/<package>/` and removes temporary files from `Android/data/<package>/files/Dumped/` once copied.

---

## Project Structure (`app/src/main/jni/`)

| File | Responsibility |
| --- | --- |
| `Includes.h` | Common headers and core state structs (`Memory`, `Menu`, JVM globals) |
| `Offsets.h` | Offset storage, defaults reset, and dump toggles |
| `Memory.h` | `/proc/self/maps` + `dl_iterate_phdr` library detection and safe in-process memory reads |
| `FNames.h` | `FString`, UTF-16 conversion, and `FName` string lookup/caching |
| `GUObjects.h` | Chunked and flat `GUObjectArray` enumeration and bulk reads |
| `Structures.h` | UE reflection object/field/property accessors |
| `PropertyFlags.h` | Text SDK property/function formatters |
| `OffsetFinder.h` | Runtime pattern & structure-based UE offset resolver |
| `SDKGenerator.h` | Multi-package C++ SDK generator (`SDK/`) |
| `Dumper.h` | File dumpers (`DumpOffsets`, `DumpLib`, `DumpStrings`, `DumpObjects`, `DumpSDK`, `DumpActors`, `DumpBones`, `DumpInternalSDK`, `DumpAll`) |
| `JavaNative.h` | Android JNI helpers, overlay/permission flow, main-looper Toasts, and Downloads export + cleanup |
| `Main.h` | Background task queue worker thread |
| `Main.cpp` | JNI entrypoints and `JNI_OnLoad` / `JNI_OnUnload` |
| `ElfFixer/` | 32-bit & 64-bit ELF memory dump reconstructor (`fix_so`) |

---

## Requirements

- Android device (Android 7.0+; Scoped Storage auto-export targets Android 10–16)
- Android Studio / JDK 17+ & Android NDK
- APK decompiler / smali injector tool (for target APK packaging)

---

## Build Instructions

1. Clone the repository:
   ```bash
   git clone https://github.com/AscarreX/UE4-Mobile-Dumper.git
   cd UE4-Mobile-Dumper
   ```
2. Build the APK using Android Studio or Gradle:
   ```bash
   ./gradlew assembleDebug
   ```
3. The built APK is written to `app/build/outputs/apk/debug/app-debug.apk`. Extract `libDumper.so` (`arm64-v8a` / `armeabi-v7a`) and the `com.bizzra.dumper` DEX/smali classes from the APK for injection.

---

## Injection & Usage

1. Add `libDumper.so` to the target APK's `lib/<abi>/` directory matching its architecture.
2. Merge the `com.bizzra.dumper` classes (`MainActivity`, `DumperCore`, `FloatingService`, `Features`, `MenuChanges`) into the target APK's DEX and register `FloatingService` plus `android.permission.SYSTEM_ALERT_WINDOW` in `AndroidManifest.xml`.
3. In the game's launcher `MainActivity.onCreate(Bundle)`, add the single hook call:
   - Java: `DumperCore.Start(this);`
   - Smali: `invoke-static {p0}, Lcom/bizzra/dumper/DumperCore;->Start(Landroid/content/Context;)V`
   *(Note: `DumperCore` loads `libDumper.so` automatically — no separate `System.loadLibrary("Dumper")` call is needed.)*
4. Launch the game, grant **Display over other apps** if prompted, and use the floating menu to scan offsets or dump libraries/SDKs.
5. Check `Download/UE4-Mobile-Dumper/<package>/` on your device for all exported files and `<package>_SDK.zip`.

---

## Troubleshooting

| Issue | Resolution |
| --- | --- |
| `Unreal library not found` | Wait until the game finishes loading `libUE4.so` / `libUnreal.so`, then trigger **Re-Scan Offsets** |
| Overlay window missing | Enable **Display over other apps** for the target app in Android Settings |
| App crashes on startup | Ensure `libDumper.so` ABI matches the game's ABI (`arm64-v8a` vs `armeabi-v7a`) and `FloatingService` is declared in `AndroidManifest.xml` |
| Exports missing from Downloads | Check the `Export to Downloads` button after dumping; if storage permission blocks copy, files remain preserved in app storage |

---

## License

Licensed under the GNU AGPL License. See [LICENSE](LICENSE).

---

## Disclaimer

This project is intended strictly for **educational and reverse-engineering research**. Do not use it to violate terms of service, tamper with online multiplayer games, or bypass protections.

---

## Credits

- **Ascarre**
- UE4 / UE5 mobile reverse-engineering community
- `ElfFixer` contributors (`kp7742`, `maiyao1988`)
