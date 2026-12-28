# Mercenaries 2: World in Flames — ISO Extraction & XEX Analysis

> **Phase 2 Deliverable** — Generated from `/Volumes/tb2/mercenaries 2 xbox360/Mercenaries 2 - World in Flames (USA) (En,Fr).iso` and cross-referenced (read-only) against **Magna Carta II** (PRIMARY template: `/Volumes/tb2/SWITCH 2/Magna Carta II`, ReXGlue SDK `v0.10.1` commit `546a082`) and **Fable 2** (secondary reference: `/Volumes/tb2/fable 2`, ReXGlue SDK `v0.10.1` commit `bd833a2a`).

## 1. ISO Extraction Summary

| Field | Value |
|---|---|
| **Source ISO** | `/Volumes/tb2/mercenaries 2 xbox360/Mercenaries 2 - World in Flames (USA) (En,Fr).iso` |
| **ISO Size** | 7,835,492,352 bytes (7.30 GiB) |
| **Disc Format** | XGD2 (XDVDFS partition at offset `0x0FD90000`, magic `MICROSOFT*XBOX*MEDIA`) |
| **Extractor Used** | `/Volumes/tb2/fable 2/Fable2RecompMac/out/sdk_tools/extract` (ReXGlue SDK XISO extractor) |
| **Output Directory** | `/Volumes/tb2/mercenaries2-mac/extracted` |
| **Extracted Files** | **55 files**, **6,319,960,096 bytes (5.89 GiB / 6.32 GB)**, **0 errors** (52s) |
| **XEX Binaries Found** | 1 (`default.xex`, 4,665,344 bytes / 4.45 MiB) |

### Key Asset Archives & Directory Layout

| Path / Group | Count | Size | Format / Notes |
|---|---:|---:|---|
| `default.xex` | 1 | 4.4 MiB | Main Xbox 360 executable (`Mercs2_Xenon_F.exe`) |
| `vz.wad` | 1 | 1.9 GiB | Main Venezuela world archive (`SCFF` v2 / `XDNI` index) |
| `english.wad` / `french.wad` | 2 | 76 MiB / 64 MiB | Localized assets (`SCFF` v2 / `XDNI`) |
| `shell.wad` / `loading.wad` | 2 | 11 MiB / 2.4 MiB | Frontend menu & loading screen assets (`SCFF` v2 / `XDNI`) |
| `shaders.bin` | 1 | 845 KiB | Precompiled Xenos shader binary bundle (big-endian header `0x0000015A`) |
| `audios/*.pws` | 4 | 1.01 GiB | Pandemic Wave Stream audio banks (`vo_stream.english.pws` 368M, `vo_stream.french.pws` 332M, `music.pws` 266M, `ambience.pws` 47M) |
| `movies/*.bik` | 43 | ~3.08 GiB | Bink 1 (`BIKi`) FMV cutscenes, intro logos (`EA.bik`, `Pandemic.bik`), menu loops (`shell_*.bik`) |
| `$systemupdate/su20076000_00000000` | 1 | 6.9 MiB | Xbox 360 dashboard update image (unused at runtime) |

## 2. `default.xex` Metadata & Decryption

Decryption and LZX decompression succeeded with **0 errors** via `/Volumes/tb2/fable 2/Fable2RecompMac/out/sdk_tools/dump` (ReXGlue SDK runtime tool mode), producing a clean 26,607,616-byte (`0x01960000`) PE image at virtual base `0x82000000`.

| Field | Value |
|---|---|
| **Magic** | `XEX2` |
| **Title ID** | `0x45410828` (Electronic Arts — *Mercenaries 2: World in Flames*) |
| **Media ID** | `0x74EDD6F0` |
| **Version / Base Version** | `0x00000001` (`0.0.0.1`) / `0x00000001` (`0.0.0.1`) |
| **Disc / Platform / ExecType** | Disc `1/1`, Platform `0`, ExecType `0` |
| **Game Region** | `0x0000FDFF` (Region-specific retail; North America / NTSC-U) |
| **Allowed Media Types** | `0x00000004` (Xbox 360 DVD-X2) |
| **Original PE Name** | `Mercs2_Xenon_F.exe` |
| **PDB Path** | `d:\projects\releaseline\mercs2\pangea\Build\Xbox 360\Final\Mercs2_Xenon_F.pdb` |
| **PE Link Timestamp** | `0x48955607` (`2008-08-03T06:53:59Z`) |
| **Image Base** | `0x82000000` |
| **Image Size** | `0x01960000` (26,607,616 bytes / 25.375 MiB) |
| **Entry Point** | `0x82584A40` |
| **PE Data Offset (in XEX)** | `0x00004000` |
| **Module Flags** | `0x00000001` (`TITLE`) |
| **System Flags** | `0x00002600` |
| **Encryption** | `1` — Normal / Retail AES-128-CBC (decrypted cleanly by ReXGlue SDK) |
| **Compression** | `2` — Normal / LZX (decompressed cleanly by ReXGlue SDK) |
| **Default Stack Size** | `0x00080000` (512 KiB) |
| **TLS Info** | 64 slots, raw data at `0x838AE400`, size `0x1C` |
| **Decryption / Extraction Issues** | **None.** Retail AES + LZX unpacks cleanly with standard ReXGlue SDK. |

### PE Sections (13 Sections)

| Section | Virtual Address | Virtual Size | Raw Offset | Raw Size | Characteristics | Flags |
|---|---:|---:|---:|---:|---:|---|
| `.rdata` | `0x82000600` | `0x0010049C` | `0x00000600` | `0x00100600` | `0x40000040` | `IDATA|R` |
| `.pdata` | `0x82100C00` | `0x000458D0` | `0x00100C00` | `0x00045A00` | `0x40000040` | `IDATA|R` |
| `BINKBSS` | `0x82146600` | `0x000028E0` | `0x00146600` | `0x00002A00` | `0x40000040` | `IDATA|R` |
| `.text` | `0x82150000` | `0x008EDDB4` | `0x00149000` | `0x008EDE00` | `0x60000020` | `CODE|X|R` |
| `BINK` | `0x82A3DE00` | `0x00010848` | `0x00A36E00` | `0x00010A00` | `0x60000020` | `CODE|X|R` |
| `.data` | `0x82A50000` | `0x00E5E0DC` | `0x00A47800` | `0x00398E00` | `0xC0000040` | `IDATA|R|W` |
| `.XBMOVIE` | `0x838AE200` | `0x0000000C` | `0x00DE0600` | `0x00000200` | `0xC0000040` | `IDATA|R|W` |
| `.tls` | `0x838AE400` | `0x0000001D` | `0x00DE0800` | `0x00000200` | `0xC0000040` | `IDATA|R|W` |
| `BINKDATA` | `0x838AE600` | `0x00003D88` | `0x00DE0A00` | `0x00003E00` | `0xC0000040` | `IDATA|R|W` |
| `.edata` | `0x838C0000` | `0x00000A25` | `0x00DE4800` | `0x00000C00` | `0x40000040` | `IDATA|R` |
| `.idata` | `0x838D0000` | `0x000004B2` | `0x00DE5400` | `0x00000600` | `0xC0000040` | `IDATA|R|W` |
| `.XBLD` | `0x838E0000` | `0x000000B0` | `0x00DE5A00` | `0x00000200` | `0x42000040` | `IDATA|R` |
| `.reloc` | `0x838E0200` | `0x000F87F0` | `0x00DE5C00` | `0x000F8800` | `0x42000040` | `IDATA|R` |

- **Code size:** `.text` (`0x8EDDB4` = 9.36 MB) + `BINK` (`0x10848` = 67.7 KB) = **~9.43 MB of PPC code**.
- **Data size:** `.data` (`0xE5E0DC` = 15.06 MB virtual, 3.77 MB initialized) + `.rdata` (`0x10049C` = 1.05 MB) + `.pdata` (`0x458D0` = 285 KB exception table).

### Static Libraries Linked in `default.xex` (11 Libraries — XDK `2.0.6995`)

| Library | Version | Role / Notes |
|---|---|---|
| `XAPILIB` | `2.0.6995.16385` | Xbox 360 Win32/XAPI runtime |
| `D3D9` | `2.0.6995.16384` | Xbox 360 Direct3D 9 (Xenos) |
| `D3DX9` | `2.0.6995.16384` | D3DX9 math/shader/texture helpers |
| `XGRAPHC` | `2.0.6995.16384` | Xbox Graphics helper library (tiling/swizzling) |
| `XBOXKRNL` | `2.0.6995.16384` | Kernel import stub library |
| `XNET` | `2.0.6995.16384` | Xbox Live / LAN networking stack |
| `XONLINE` | `2.0.6995.16384` | Xbox Live online services (co-op/leaderboards/invitations) |
| `XHV` | `2.0.6995.16384` | Xbox Live Headset/Voice (VoIP for 2-player co-op) |
| `LIBCMT` | `2.0.6995.16384` | Multithreaded C/C++ runtime |
| `XAUD` | `2.0.6995.16384` | **XAudio1** (not XAudio2!) — uses `XAudio*` kernel/XMA path |
| `XMP` | `2.0.6995.16384` | Xbox Media Player (custom soundtrack integration) |

## 3. Kernel & XAM Import Analysis & Cross-Reference (Magna Carta II Primary, Fable 2 Secondary)

`default.xex` dynamically imports from **2 modules only** (`xam.xex` and `xboxkrnl.exe`; no `xbdm.xex` or external DLLs; XAudio1/XInput/XOnline/XNet are statically linked via XDK 2.0.6995). **Magna Carta II's ReXGlue SDK (`546a082`, v0.10.1)** and **Fable 2's ReXGlue SDK (`bd833a2a`, v0.10.1)** have **identical** implementation/stub coverage across all 271 Mercenaries 2 imports (0 differences, 0 missing symbols):

| Module | Total Ordinals | ReXGlue SDK `IMPL` | ReXGlue SDK `STUB` | ReXGlue SDK `MISSING` | Unique vs Magna Carta II (Primary) | Unique vs Fable 2 (Secondary) | Unique vs BOTH |
|---|---:|---:|---:|---:|---:|---:|---:|
| `xam.xex` | 109 (functions) | 87 | 22 | **0** | **32** (21 impl, 11 stub) | 25 (15 impl, 10 stub) | **16** (11 impl, 5 stub) |
| `xboxkrnl.exe` | 162 (151 fn + 11 var) | 152 (141 fn + 11 var) | 10 | **0** | **12** (11 impl, 1 stub) | 7 (6 impl, 1 stub) | **7** (6 impl, 1 stub) |
| **Total** | **271** | **239** | **32** | **0** | **44** (32 impl, 12 stub) | **32** (21 impl, 11 stub) | **23** (17 impl, 6 stub) |

> **Key Takeaway:** **Zero** imports are missing from the Magna Carta II ReXGlue SDK (`v0.10.1`, `546a082`). All 271 imports (including all 11 `xboxkrnl.exe` variable imports) will link cleanly out of the box. Furthermore, Magna Carta II already exercises 9 XNet/XamContent/UI imports that Fable 2 did not (`NetDll_getsockopt`, `NetDll_getsockname`, `NetDll_WSACreateEvent`, `NetDll_XNetCreateKey`, `NetDll_XNetDnsLookup/Release`, `NetDll_XNetQosLookup`, `NetDll_XNetGetEthernetLinkStatus`, `XamContentGetDeviceData`, `XamShowGameInviteUI`). The only truly new stubbed imports relative to Magna Carta II are **12 `SDK_STUB`s** (11 in `xam.xex` — online/VoIP/Live UI — and 1 in `xboxkrnl.exe`: `IoDismountVolume`).

### 3.1 Unique Imports vs Magna Carta II (Primary Reference)

#### Unique `xam.xex` Imports vs Magna Carta II (32)

| Ordinal | Symbol | ReXGlue SDK Status | In Fable 2? | Impact / Notes |
|---:|---|---|---|---|
| `0x0005` (5) | `NetDll_shutdown` | `SDK_IMPL` | **No (Unique to both)** | Socket shutdown (EA FESL / DirtySock) |
| `0x000A` (10) | `NetDll_getpeername` | `SDK_STUB` | **No (Unique to both)** | Stubbed — DirtySock peer query |
| `0x000F` (15) | `NetDll_select` | `SDK_IMPL` | Yes | Socket select (DirtySock) |
| `0x0010` (16) | `NetDll_WSAGetOverlappedResult` | `SDK_STUB` | Yes | Stubbed — overlapped socket result |
| `0x0013` (19) | `NetDll_WSARecv` | `SDK_STUB` | **No (Unique to both)** | Stubbed — overlapped socket recv (co-op / FESL / Massive ads) |
| `0x0015` (21) | `NetDll_WSARecvFrom` | `SDK_IMPL` | Yes | UDP recvfrom |
| `0x001E` (30) | `NetDll_WSACloseEvent` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK |
| `0x001F` (31) | `NetDll_WSASetEvent` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK |
| `0x0020` (32) | `NetDll_WSAResetEvent` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK |
| `0x0021` (33) | `NetDll_WSAWaitForMultipleEvents` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK |
| `0x0022` (34) | `NetDll___WSAFDIsSet` | `SDK_IMPL` | Yes | Implemented in SDK |
| `0x003A` (58) | `NetDll_XNetServerToInAddr` | `SDK_STUB` | **No (Unique to both)** | Stubbed — EA FESL server resolution (`XNetServerToInAddr failed`) |
| `0x003C` (60) | `NetDll_XNetInAddrToXnAddr` | `SDK_IMPL` | Yes | Implemented in SDK |
| `0x0041` (65) | `NetDll_XNetConnect` | `SDK_STUB` | Yes | Stubbed — co-op peer connect |
| `0x0042` (66) | `NetDll_XNetGetConnectStatus` | `SDK_STUB` | Yes | Stubbed — co-op connect status |
| `0x0047` (71) | `NetDll_XNetQosServiceLookup` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK |
| `0x0135` (309) | `XNetLogonGetMachineID` | `SDK_STUB` | **No (Unique to both)** | Stubbed — Xbox Live machine ID |
| `0x01AF` (431) | `XamTaskSchedule` | `SDK_IMPL` | Yes | Implemented in SDK |
| `0x01B1` (433) | `XamTaskCloseHandle` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK |
| `0x01B3` (435) | `XamTaskShouldExit` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK |
| `0x01F8` (504) | `XMsgCancelIORequest` | `SDK_IMPL` | Yes | Implemented in SDK |
| `0x0217` (535) | `XamUserGetMembershipTierFromXUID` | `SDK_STUB` | Yes | Stubbed — Xbox Live Gold/Silver check |
| `0x0218` (536) | `XamUserGetOnlineCountryFromXUID` | `SDK_STUB` | Yes | Stubbed — Xbox Live country check |
| `0x024E` (590) | `XamCreateEnumeratorHandle` | `SDK_IMPL` | Yes | Implemented in SDK |
| `0x024F` (591) | `XamGetPrivateEnumStructureFromHandle` | `SDK_IMPL` | Yes | Implemented in SDK |
| `0x025B` (603) | `XamContentDelete` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK (savegame delete) |
| `0x0260` (608) | `XamContentSetThumbnail` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK (savegame thumbnail) |
| `0x02E7` (743) | `XamShowMarketplaceDownloadItemsUI` | `SDK_STUB` | **No (Unique to both)** | Stubbed — DLC marketplace blade UI |
| `0x030C` (780) | `XamVoiceCreate` | `SDK_IMPL` | Yes | Implemented in SDK (XHV VoIP) |
| `0x030D` (781) | `XamVoiceHeadsetPresent` | `SDK_IMPL` | Yes | Implemented in SDK (XHV VoIP) |
| `0x030E` (782) | `XamVoiceSubmitPacket` | `SDK_STUB` | Yes | Stubbed — XHV VoIP packet submit |
| `0x030F` (783) | `XamVoiceClose` | `SDK_IMPL` | Yes | Implemented in SDK (XHV VoIP) |

#### Unique `xboxkrnl.exe` Imports vs Magna Carta II (12)

| Ordinal | Symbol | ReXGlue SDK Status | In Fable 2? | Impact / Notes |
|---:|---|---|---|---|
| `0x003B` (59) | `IoDismountVolume` | `SDK_STUB` | **No (Unique to both)** | Stubbed — cache partition (`cache:\$cache$`) dismount; benign if returning `STATUS_SUCCESS` |
| `0x003C` (60) | `IoDismountVolumeByFileHandle` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK — cache partition dismount |
| `0x00CD` (205) | `NtCancelTimer` | `SDK_IMPL` | Yes | Implemented in SDK — kernel timer |
| `0x00D5` (213) | `NtCreateSemaphore` | `SDK_IMPL` | Yes | Implemented in SDK — synchronization |
| `0x00D7` (215) | `NtCreateTimer` | `SDK_IMPL` | Yes | Implemented in SDK — kernel timer |
| `0x00D9` (217) | `NtDeviceIoControlFile` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK — device/cache IOCTL |
| `0x00F3` (243) | `NtReleaseSemaphore` | `SDK_IMPL` | Yes | Implemented in SDK — synchronization |
| `0x00FA` (250) | `NtSetTimerEx` | `SDK_IMPL` | Yes | Implemented in SDK — kernel timer |
| `0x019B` (411) | `XexLoadImageHeaders` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK — XEX header query |
| `0x01FF` (511) | `XAudioGetSpeakerConfig` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK — XAudio1 speaker layout query |
| `0x0256` (598) | `XeKeysConsolePrivateKeySign` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK — console signing (save/online) |
| `0x0257` (599) | `XeKeysConsoleSignatureVerification` | `SDK_IMPL` | **No (Unique to both)** | Implemented in SDK — signature check |

### 3.2 Complete `xam.xex` Import List (109 Ordinals)

| Ordinal | Symbol | SDK Status | In Magna Carta II? | In Fable 2? |
|---:|---|---|---|---|
| `0x0001` (1) | `NetDll_WSAStartup` | `SDK_IMPL` | Yes | Yes |
| `0x0002` (2) | `NetDll_WSACleanup` | `SDK_IMPL` | Yes | Yes |
| `0x0003` (3) | `NetDll_socket` | `SDK_IMPL` | Yes | Yes |
| `0x0004` (4) | `NetDll_closesocket` | `SDK_IMPL` | Yes | Yes |
| `0x0005` (5) | `NetDll_shutdown` | `SDK_IMPL` | **No** | **No** |
| `0x0006` (6) | `NetDll_ioctlsocket` | `SDK_IMPL` | Yes | Yes |
| `0x0007` (7) | `NetDll_setsockopt` | `SDK_IMPL` | Yes | Yes |
| `0x0008` (8) | `NetDll_getsockopt` | `SDK_STUB` | Yes | **No** |
| `0x0009` (9) | `NetDll_getsockname` | `SDK_STUB` | Yes | **No** |
| `0x000A` (10) | `NetDll_getpeername` | `SDK_STUB` | **No** | **No** |
| `0x000B` (11) | `NetDll_bind` | `SDK_IMPL` | Yes | Yes |
| `0x000C` (12) | `NetDll_connect` | `SDK_IMPL` | Yes | Yes |
| `0x000D` (13) | `NetDll_listen` | `SDK_IMPL` | Yes | Yes |
| `0x000E` (14) | `NetDll_accept` | `SDK_IMPL` | Yes | Yes |
| `0x000F` (15) | `NetDll_select` | `SDK_IMPL` | **No** | Yes |
| `0x0010` (16) | `NetDll_WSAGetOverlappedResult` | `SDK_STUB` | **No** | Yes |
| `0x0012` (18) | `NetDll_recv` | `SDK_IMPL` | Yes | Yes |
| `0x0013` (19) | `NetDll_WSARecv` | `SDK_STUB` | **No** | **No** |
| `0x0014` (20) | `NetDll_recvfrom` | `SDK_IMPL` | Yes | Yes |
| `0x0015` (21) | `NetDll_WSARecvFrom` | `SDK_IMPL` | **No** | Yes |
| `0x0016` (22) | `NetDll_send` | `SDK_IMPL` | Yes | Yes |
| `0x0018` (24) | `NetDll_sendto` | `SDK_IMPL` | Yes | Yes |
| `0x001A` (26) | `NetDll_inet_addr` | `SDK_IMPL` | Yes | Yes |
| `0x001B` (27) | `NetDll_WSAGetLastError` | `SDK_IMPL` | Yes | Yes |
| `0x001D` (29) | `NetDll_WSACreateEvent` | `SDK_IMPL` | Yes | **No** |
| `0x001E` (30) | `NetDll_WSACloseEvent` | `SDK_IMPL` | **No** | **No** |
| `0x001F` (31) | `NetDll_WSASetEvent` | `SDK_IMPL` | **No** | **No** |
| `0x0020` (32) | `NetDll_WSAResetEvent` | `SDK_IMPL` | **No** | **No** |
| `0x0021` (33) | `NetDll_WSAWaitForMultipleEvents` | `SDK_IMPL` | **No** | **No** |
| `0x0022` (34) | `NetDll___WSAFDIsSet` | `SDK_IMPL` | **No** | Yes |
| `0x0033` (51) | `NetDll_XNetStartup` | `SDK_IMPL` | Yes | Yes |
| `0x0034` (52) | `NetDll_XNetCleanup` | `SDK_IMPL` | Yes | Yes |
| `0x0035` (53) | `NetDll_XNetRandom` | `SDK_IMPL` | Yes | Yes |
| `0x0036` (54) | `NetDll_XNetCreateKey` | `SDK_STUB` | Yes | **No** |
| `0x0037` (55) | `NetDll_XNetRegisterKey` | `SDK_STUB` | Yes | Yes |
| `0x0038` (56) | `NetDll_XNetUnregisterKey` | `SDK_STUB` | Yes | Yes |
| `0x0039` (57) | `NetDll_XNetXnAddrToInAddr` | `SDK_IMPL` | Yes | Yes |
| `0x003A` (58) | `NetDll_XNetServerToInAddr` | `SDK_STUB` | **No** | **No** |
| `0x003C` (60) | `NetDll_XNetInAddrToXnAddr` | `SDK_IMPL` | **No** | Yes |
| `0x0041` (65) | `NetDll_XNetConnect` | `SDK_STUB` | **No** | Yes |
| `0x0042` (66) | `NetDll_XNetGetConnectStatus` | `SDK_STUB` | **No** | Yes |
| `0x0043` (67) | `NetDll_XNetDnsLookup` | `SDK_IMPL` | Yes | **No** |
| `0x0044` (68) | `NetDll_XNetDnsRelease` | `SDK_IMPL` | Yes | **No** |
| `0x0045` (69) | `NetDll_XNetQosListen` | `SDK_IMPL` | Yes | Yes |
| `0x0046` (70) | `NetDll_XNetQosLookup` | `SDK_STUB` | Yes | **No** |
| `0x0047` (71) | `NetDll_XNetQosServiceLookup` | `SDK_IMPL` | **No** | **No** |
| `0x0048` (72) | `NetDll_XNetQosRelease` | `SDK_IMPL` | Yes | Yes |
| `0x0049` (73) | `NetDll_XNetGetTitleXnAddr` | `SDK_IMPL` | Yes | Yes |
| `0x004B` (75) | `NetDll_XNetGetEthernetLinkStatus` | `SDK_IMPL` | Yes | **No** |
| `0x0135` (309) | `XNetLogonGetMachineID` | `SDK_STUB` | **No** | **No** |
| `0x0136` (310) | `XNetLogonGetTitleID` | `SDK_STUB` | Yes | Yes |
| `0x0190` (400) | `XamInputGetCapabilities` | `SDK_IMPL` | Yes | Yes |
| `0x0191` (401) | `XamInputGetState` | `SDK_IMPL` | Yes | Yes |
| `0x0192` (402) | `XamInputSetState` | `SDK_IMPL` | Yes | Yes |
| `0x01A4` (420) | `XamLoaderLaunchTitle` | `SDK_IMPL` | Yes | Yes |
| `0x01A9` (425) | `XamLoaderTerminateTitle` | `SDK_IMPL` | Yes | Yes |
| `0x01AF` (431) | `XamTaskSchedule` | `SDK_IMPL` | **No** | Yes |
| `0x01B1` (433) | `XamTaskCloseHandle` | `SDK_IMPL` | **No** | **No** |
| `0x01B3` (435) | `XamTaskShouldExit` | `SDK_IMPL` | **No** | **No** |
| `0x01EA` (490) | `XamAlloc` | `SDK_IMPL` | Yes | Yes |
| `0x01EC` (492) | `XamFree` | `SDK_IMPL` | Yes | Yes |
| `0x01F4` (500) | `XMsgInProcessCall` | `SDK_IMPL` | Yes | Yes |
| `0x01F7` (503) | `XMsgStartIORequest` | `SDK_IMPL` | Yes | Yes |
| `0x01F8` (504) | `XMsgCancelIORequest` | `SDK_IMPL` | **No** | Yes |
| `0x01FC` (508) | `XMsgStartIORequestEx` | `SDK_IMPL` | Yes | Yes |
| `0x020A` (522) | `XamUserGetXUID` | `SDK_IMPL` | Yes | Yes |
| `0x020E` (526) | `XamUserGetName` | `SDK_IMPL` | Yes | Yes |
| `0x0210` (528) | `XamUserGetSigninState` | `SDK_IMPL` | Yes | Yes |
| `0x0212` (530) | `XamUserCheckPrivilege` | `SDK_IMPL` | Yes | Yes |
| `0x0213` (531) | `XamUserAreUsersFriends` | `SDK_IMPL` | Yes | Yes |
| `0x0217` (535) | `XamUserGetMembershipTierFromXUID` | `SDK_STUB` | **No** | Yes |
| `0x0218` (536) | `XamUserGetOnlineCountryFromXUID` | `SDK_STUB` | **No** | Yes |
| `0x0219` (537) | `XamUserReadProfileSettings` | `SDK_IMPL` | Yes | Yes |
| `0x021A` (538) | `XamUserWriteProfileSettings` | `SDK_IMPL` | Yes | Yes |
| `0x0227` (551) | `XamUserGetSigninInfo` | `SDK_IMPL` | Yes | Yes |
| `0x024E` (590) | `XamCreateEnumeratorHandle` | `SDK_IMPL` | **No** | Yes |
| `0x024F` (591) | `XamGetPrivateEnumStructureFromHandle` | `SDK_IMPL` | **No** | Yes |
| `0x0250` (592) | `XamEnumerate` | `SDK_IMPL` | Yes | Yes |
| `0x0259` (601) | `XamContentCreateEx` | `SDK_IMPL` | Yes | Yes |
| `0x025A` (602) | `XamContentClose` | `SDK_IMPL` | Yes | Yes |
| `0x025B` (603) | `XamContentDelete` | `SDK_IMPL` | **No** | **No** |
| `0x025C` (604) | `XamContentCreateEnumerator` | `SDK_IMPL` | Yes | Yes |
| `0x025E` (606) | `XamContentGetDeviceData` | `SDK_IMPL` | Yes | **No** |
| `0x0260` (608) | `XamContentSetThumbnail` | `SDK_IMPL` | **No** | **No** |
| `0x0280` (640) | `XamGetExecutionId` | `SDK_IMPL` | Yes | Yes |
| `0x0282` (642) | `XamGetSystemVersion` | `SDK_IMPL` | Yes | Yes |
| `0x028A` (650) | `XamNotifyCreateListener` | `SDK_IMPL` | Yes | Yes |
| `0x028B` (651) | `XNotifyGetNext` | `SDK_IMPL` | Yes | Yes |
| `0x02BC` (700) | `XamShowSigninUI` | `SDK_IMPL` | Yes | Yes |
| `0x02C1` (705) | `XamShowKeyboardUI` | `SDK_IMPL` | Yes | Yes |
| `0x02C5` (709) | `XamShowAchievementsUI` | `SDK_STUB` | Yes | Yes |
| `0x02C7` (711) | `XamShowMarketplaceUI` | `SDK_STUB` | Yes | Yes |
| `0x02CB` (715) | `XamShowDeviceSelectorUI` | `SDK_IMPL` | Yes | Yes |
| `0x02CD` (717) | `XamShowGameInviteUI` | `SDK_STUB` | Yes | **No** |
| `0x02D5` (725) | `XamShowGamerCardUIForXUID` | `SDK_STUB` | Yes | Yes |
| `0x02D9` (729) | `XamShowDirtyDiscErrorUI` | `SDK_IMPL` | Yes | Yes |
| `0x02DC` (732) | `XamShowMessageBoxUIEx` | `SDK_IMPL` | Yes | Yes |
| `0x02E7` (743) | `XamShowMarketplaceDownloadItemsUI` | `SDK_STUB` | **No** | **No** |
| `0x02EE` (750) | `XamUserCreateAchievementEnumerator` | `SDK_IMPL` | Yes | Yes |
| `0x030C` (780) | `XamVoiceCreate` | `SDK_IMPL` | **No** | Yes |
| `0x030D` (781) | `XamVoiceHeadsetPresent` | `SDK_IMPL` | **No** | Yes |
| `0x030E` (782) | `XamVoiceSubmitPacket` | `SDK_STUB` | **No** | Yes |
| `0x030F` (783) | `XamVoiceClose` | `SDK_IMPL` | **No** | Yes |
| `0x0316` (790) | `XamSessionCreateHandle` | `SDK_IMPL` | Yes | Yes |
| `0x0317` (791) | `XamSessionRefObjByHandle` | `SDK_IMPL` | Yes | Yes |
| `0x03CB` (971) | `XGetAVPack` | `SDK_IMPL` | Yes | Yes |
| `0x03CC` (972) | `XGetGameRegion` | `SDK_IMPL` | Yes | Yes |
| `0x03CD` (973) | `XGetLanguage` | `SDK_IMPL` | Yes | Yes |
| `0x03D1` (977) | `XGetVideoMode` | `SDK_IMPL` | Yes | Yes |

### 3.3 Complete `xboxkrnl.exe` Import List (162 Ordinals: 151 Functions + 11 Variables)

#### Variable Imports (11 — All Implemented in ReXGlue SDK)

| Ordinal | Symbol | IAT Slot | SDK Guest Address | SDK Status |
|---:|---|---:|---:|---|
| `0x001B` (27) | `ExThreadObjectType` | `0x820007CC` | `0x30000000` | `SDK_IMPL (Variable)` |
| `0x0059` (89) | `KeDebugMonitorData` | `0x820007C0` | `0x30002000` | `SDK_IMPL (Variable)` |
| `0x00AD` (173) | `KeTimeStampBundle` | `0x820007B8` | `0x3000A000` | `SDK_IMPL (Variable)` |
| `0x0156` (342) | `XboxHardwareInfo` | `0x82000980` | `0x30004000` | `SDK_IMPL (Variable)` |
| `0x0158` (344) | `XboxKrnlVersion` | `0x82000944` | `0x30009000` | `SDK_IMPL (Variable)` |
| `0x0193` (403) | `XexExecutableModuleHandle` | `0x82000960` | `0x30006000` | `SDK_IMPL (Variable)` |
| `0x01AE` (430) | `ExLoadedCommandLine` | `0x820008F0` | `0x30008000` | `SDK_IMPL (Variable)` |
| `0x01BE` (446) | `VdGlobalDevice` | `0x82000804` | `0xFFCAE000` | `SDK_IMPL (Variable)` |
| `0x01C0` (448) | `VdGpuClockInMHz` | `0x82000868` | `0xFFCAC000` | `SDK_IMPL (Variable)` |
| `0x01C1` (449) | `VdHSIOCalibrationLock` | `0x82000878` | `0xFFCAB000` | `SDK_IMPL (Variable)` |
| `0x0266` (614) | `KeCertMonitorData` | `0x82000800` | `0x30003000` | `SDK_IMPL (Variable)` |

#### Function Imports (151)

| Ordinal | Symbol | SDK Status | In Magna Carta II? | In Fable 2? |
|---:|---|---|---|---|
| `0x0001` (1) | `DbgBreakPoint` | `SDK_IMPL` | Yes | Yes |
| `0x0003` (3) | `DbgPrint` | `SDK_IMPL` | Yes | Yes |
| `0x000B` (11) | `ExAllocatePoolTypeWithTag` | `SDK_IMPL` | Yes | Yes |
| `0x000D` (13) | `ExCreateThread` | `SDK_IMPL` | Yes | Yes |
| `0x000F` (15) | `ExFreePool` | `SDK_IMPL` | Yes | Yes |
| `0x0010` (16) | `ExGetXConfigSetting` | `SDK_IMPL` | Yes | Yes |
| `0x0015` (21) | `ExRegisterTitleTerminateNotification` | `SDK_IMPL` | Yes | Yes |
| `0x0019` (25) | `ExTerminateThread` | `SDK_IMPL` | Yes | Yes |
| `0x0028` (40) | `HalReturnToFirmware` | `SDK_IMPL` | Yes | Yes |
| `0x0034` (52) | `IoCheckShareAccess` | `SDK_STUB` | Yes | Yes |
| `0x0035` (53) | `IoCompleteRequest` | `SDK_STUB` | Yes | Yes |
| `0x0037` (55) | `IoCreateDevice` | `SDK_IMPL` | Yes | Yes |
| `0x0039` (57) | `IoDeleteDevice` | `SDK_STUB` | Yes | Yes |
| `0x003B` (59) | `IoDismountVolume` | `SDK_STUB` | **No** | **No** |
| `0x003C` (60) | `IoDismountVolumeByFileHandle` | `SDK_IMPL` | **No** | **No** |
| `0x0041` (65) | `IoInvalidDeviceRequest` | `SDK_STUB` | Yes | Yes |
| `0x0045` (69) | `IoRemoveShareAccess` | `SDK_STUB` | Yes | Yes |
| `0x0047` (71) | `IoSetShareAccess` | `SDK_STUB` | Yes | Yes |
| `0x004D` (77) | `KeAcquireSpinLockAtRaisedIrql` | `SDK_IMPL` | Yes | Yes |
| `0x0052` (82) | `KeBugCheck` | `SDK_IMPL` | Yes | Yes |
| `0x0053` (83) | `KeBugCheckEx` | `SDK_IMPL` | Yes | Yes |
| `0x005A` (90) | `KeDelayExecutionThread` | `SDK_IMPL` | Yes | Yes |
| `0x005F` (95) | `KeEnterCriticalRegion` | `SDK_IMPL` | Yes | Yes |
| `0x0066` (102) | `KeGetCurrentProcessType` | `SDK_IMPL` | Yes | Yes |
| `0x006B` (107) | `KeLockL2` | `SDK_IMPL` | Yes | Yes |
| `0x006C` (108) | `KeUnlockL2` | `SDK_IMPL` | Yes | Yes |
| `0x0074` (116) | `KeInitializeSemaphore` | `SDK_IMPL` | Yes | Yes |
| `0x007D` (125) | `KeLeaveCriticalRegion` | `SDK_IMPL` | Yes | Yes |
| `0x0083` (131) | `KeQueryPerformanceFrequency` | `SDK_IMPL` | Yes | Yes |
| `0x0084` (132) | `KeQuerySystemTime` | `SDK_IMPL` | Yes | Yes |
| `0x0085` (133) | `KeRaiseIrqlToDpcLevel` | `SDK_IMPL` | Yes | Yes |
| `0x0088` (136) | `KeReleaseSemaphore` | `SDK_IMPL` | Yes | Yes |
| `0x0089` (137) | `KeReleaseSpinLockFromRaisedIrql` | `SDK_IMPL` | Yes | Yes |
| `0x008F` (143) | `KeResetEvent` | `SDK_IMPL` | Yes | Yes |
| `0x0092` (146) | `KeResumeThread` | `SDK_IMPL` | Yes | Yes |
| `0x0097` (151) | `KeSetAffinityThread` | `SDK_IMPL` | Yes | Yes |
| `0x0099` (153) | `KeSetBasePriorityThread` | `SDK_IMPL` | Yes | Yes |
| `0x009D` (157) | `KeSetEvent` | `SDK_IMPL` | Yes | Yes |
| `0x00AE` (174) | `KeTryToAcquireSpinLockAtRaisedIrql` | `SDK_IMPL` | Yes | Yes |
| `0x00AF` (175) | `KeWaitForMultipleObjects` | `SDK_IMPL` | Yes | Yes |
| `0x00B0` (176) | `KeWaitForSingleObject` | `SDK_IMPL` | Yes | Yes |
| `0x00B1` (177) | `KfAcquireSpinLock` | `SDK_IMPL` | Yes | Yes |
| `0x00B3` (179) | `KfLowerIrql` | `SDK_IMPL` | Yes | Yes |
| `0x00B4` (180) | `KfReleaseSpinLock` | `SDK_IMPL` | Yes | Yes |
| `0x00BA` (186) | `MmAllocatePhysicalMemoryEx` | `SDK_IMPL` | Yes | Yes |
| `0x00BD` (189) | `MmFreePhysicalMemory` | `SDK_IMPL` | Yes | Yes |
| `0x00BE` (190) | `MmGetPhysicalAddress` | `SDK_IMPL` | Yes | Yes |
| `0x00C4` (196) | `MmQueryAddressProtect` | `SDK_IMPL` | Yes | Yes |
| `0x00C6` (198) | `MmQueryStatistics` | `SDK_IMPL` | Yes | Yes |
| `0x00C7` (199) | `MmSetAddressProtect` | `SDK_IMPL` | Yes | Yes |
| `0x00CC` (204) | `NtAllocateVirtualMemory` | `SDK_IMPL` | Yes | Yes |
| `0x00CD` (205) | `NtCancelTimer` | `SDK_IMPL` | **No** | Yes |
| `0x00CE` (206) | `NtClearEvent` | `SDK_IMPL` | Yes | Yes |
| `0x00CF` (207) | `NtClose` | `SDK_IMPL` | Yes | Yes |
| `0x00D1` (209) | `NtCreateEvent` | `SDK_IMPL` | Yes | Yes |
| `0x00D2` (210) | `NtCreateFile` | `SDK_IMPL` | Yes | Yes |
| `0x00D4` (212) | `NtCreateMutant` | `SDK_IMPL` | Yes | Yes |
| `0x00D5` (213) | `NtCreateSemaphore` | `SDK_IMPL` | **No** | Yes |
| `0x00D7` (215) | `NtCreateTimer` | `SDK_IMPL` | **No** | Yes |
| `0x00D9` (217) | `NtDeviceIoControlFile` | `SDK_IMPL` | **No** | **No** |
| `0x00DA` (218) | `NtDuplicateObject` | `SDK_IMPL` | Yes | Yes |
| `0x00DB` (219) | `NtFlushBuffersFile` | `SDK_IMPL` | Yes | Yes |
| `0x00DC` (220) | `NtFreeVirtualMemory` | `SDK_IMPL` | Yes | Yes |
| `0x00DF` (223) | `NtOpenFile` | `SDK_IMPL` | Yes | Yes |
| `0x00E4` (228) | `NtQueryDirectoryFile` | `SDK_IMPL` | Yes | Yes |
| `0x00E7` (231) | `NtQueryFullAttributesFile` | `SDK_IMPL` | Yes | Yes |
| `0x00E8` (232) | `NtQueryInformationFile` | `SDK_IMPL` | Yes | Yes |
| `0x00EE` (238) | `NtQueryVirtualMemory` | `SDK_IMPL` | Yes | Yes |
| `0x00EF` (239) | `NtQueryVolumeInformationFile` | `SDK_IMPL` | Yes | Yes |
| `0x00F0` (240) | `NtReadFile` | `SDK_IMPL` | Yes | Yes |
| `0x00F1` (241) | `NtReadFileScatter` | `SDK_IMPL` | Yes | Yes |
| `0x00F2` (242) | `NtReleaseMutant` | `SDK_IMPL` | Yes | Yes |
| `0x00F3` (243) | `NtReleaseSemaphore` | `SDK_IMPL` | **No** | Yes |
| `0x00F5` (245) | `NtResumeThread` | `SDK_IMPL` | Yes | Yes |
| `0x00F6` (246) | `NtSetEvent` | `SDK_IMPL` | Yes | Yes |
| `0x00F7` (247) | `NtSetInformationFile` | `SDK_IMPL` | Yes | Yes |
| `0x00FA` (250) | `NtSetTimerEx` | `SDK_IMPL` | **No** | Yes |
| `0x00FD` (253) | `NtWaitForSingleObjectEx` | `SDK_IMPL` | Yes | Yes |
| `0x00FE` (254) | `NtWaitForMultipleObjectsEx` | `SDK_IMPL` | Yes | Yes |
| `0x00FF` (255) | `NtWriteFile` | `SDK_IMPL` | Yes | Yes |
| `0x0103` (259) | `ObCreateSymbolicLink` | `SDK_IMPL` | Yes | Yes |
| `0x0104` (260) | `ObDeleteSymbolicLink` | `SDK_IMPL` | Yes | Yes |
| `0x0105` (261) | `ObDereferenceObject` | `SDK_IMPL` | Yes | Yes |
| `0x0109` (265) | `ObIsTitleObject` | `SDK_STUB` | Yes | Yes |
| `0x010F` (271) | `ObReferenceObject` | `SDK_STUB` | Yes | Yes |
| `0x0110` (272) | `ObReferenceObjectByHandle` | `SDK_IMPL` | Yes | Yes |
| `0x0119` (281) | `RtlCaptureContext` | `SDK_IMPL` | Yes | Yes |
| `0x011B` (283) | `RtlCompareMemoryUlong` | `SDK_IMPL` | Yes | Yes |
| `0x011D` (285) | `RtlCompareStringN` | `SDK_IMPL` | Yes | Yes |
| `0x0125` (293) | `RtlEnterCriticalSection` | `SDK_IMPL` | Yes | Yes |
| `0x0126` (294) | `RtlFillMemoryUlong` | `SDK_IMPL` | Yes | Yes |
| `0x012B` (299) | `RtlImageXexHeaderField` | `SDK_IMPL` | Yes | Yes |
| `0x012C` (300) | `RtlInitAnsiString` | `SDK_IMPL` | Yes | Yes |
| `0x012E` (302) | `RtlInitializeCriticalSection` | `SDK_IMPL` | Yes | Yes |
| `0x012F` (303) | `RtlInitializeCriticalSectionAndSpinCount` | `SDK_IMPL` | Yes | Yes |
| `0x0130` (304) | `RtlLeaveCriticalSection` | `SDK_IMPL` | Yes | Yes |
| `0x0133` (307) | `RtlMultiByteToUnicodeN` | `SDK_IMPL` | Yes | Yes |
| `0x0135` (309) | `RtlNtStatusToDosError` | `SDK_IMPL` | Yes | Yes |
| `0x0136` (310) | `RtlRaiseException` | `SDK_IMPL` | Yes | Yes |
| `0x013A` (314) | `_snprintf` | `SDK_IMPL` | Yes | Yes |
| `0x013B` (315) | `sprintf` | `SDK_IMPL` | Yes | Yes |
| `0x013F` (319) | `RtlTimeFieldsToTime` | `SDK_IMPL` | Yes | Yes |
| `0x0140` (320) | `RtlTimeToTimeFields` | `SDK_IMPL` | Yes | Yes |
| `0x0141` (321) | `RtlTryEnterCriticalSection` | `SDK_IMPL` | Yes | Yes |
| `0x0143` (323) | `RtlUnicodeToMultiByteN` | `SDK_IMPL` | Yes | Yes |
| `0x0147` (327) | `RtlUnwind` | `SDK_IMPL` | Yes | Yes |
| `0x0149` (329) | `RtlUpcaseUnicodeChar` | `SDK_STUB` | Yes | Yes |
| `0x014D` (333) | `_vsnprintf` | `SDK_IMPL` | Yes | Yes |
| `0x0152` (338) | `KeTlsAlloc` | `SDK_IMPL` | Yes | Yes |
| `0x0153` (339) | `KeTlsFree` | `SDK_IMPL` | Yes | Yes |
| `0x0154` (340) | `KeTlsGetValue` | `SDK_IMPL` | Yes | Yes |
| `0x0155` (341) | `KeTlsSetValue` | `SDK_IMPL` | Yes | Yes |
| `0x0192` (402) | `XeCryptSha` | `SDK_IMPL` | Yes | Yes |
| `0x0194` (404) | `XexCheckExecutablePrivilege` | `SDK_IMPL` | Yes | Yes |
| `0x0195` (405) | `XexGetModuleHandle` | `SDK_IMPL` | Yes | Yes |
| `0x0197` (407) | `XexGetProcedureAddress` | `SDK_IMPL` | Yes | Yes |
| `0x019B` (411) | `XexLoadImageHeaders` | `SDK_IMPL` | **No** | **No** |
| `0x01A5` (421) | `__C_specific_handler` | `SDK_IMPL` | Yes | Yes |
| `0x01B1` (433) | `VdCallGraphicsNotificationRoutines` | `SDK_IMPL` | Yes | Yes |
| `0x01B4` (436) | `VdEnableDisableClockGating` | `SDK_IMPL` | Yes | Yes |
| `0x01B6` (438) | `VdEnableRingBufferRPtrWriteBack` | `SDK_IMPL` | Yes | Yes |
| `0x01B9` (441) | `VdGetCurrentDisplayGamma` | `SDK_IMPL` | Yes | Yes |
| `0x01BA` (442) | `VdGetCurrentDisplayInformation` | `SDK_IMPL` | Yes | Yes |
| `0x01BD` (445) | `VdGetSystemCommandBuffer` | `SDK_IMPL` | Yes | Yes |
| `0x01C2` (450) | `VdInitializeEngines` | `SDK_IMPL` | Yes | Yes |
| `0x01C3` (451) | `VdInitializeRingBuffer` | `SDK_IMPL` | Yes | Yes |
| `0x01C5` (453) | `VdInitializeScalerCommandBuffer` | `SDK_IMPL` | Yes | Yes |
| `0x01C6` (454) | `VdIsHSIOTrainingSucceeded` | `SDK_IMPL` | Yes | Yes |
| `0x01C7` (455) | `VdPersistDisplay` | `SDK_IMPL` | Yes | Yes |
| `0x01C9` (457) | `VdQueryVideoFlags` | `SDK_IMPL` | Yes | Yes |
| `0x01CA` (458) | `VdQueryVideoMode` | `SDK_IMPL` | Yes | Yes |
| `0x01D3` (467) | `VdSetDisplayMode` | `SDK_IMPL` | Yes | Yes |
| `0x01D5` (469) | `VdSetGraphicsInterruptCallback` | `SDK_IMPL` | Yes | Yes |
| `0x01D9` (473) | `VdSetSystemCommandBufferGpuIdentifierAddress` | `SDK_IMPL` | Yes | Yes |
| `0x01DC` (476) | `VdShutdownEngines` | `SDK_IMPL` | Yes | Yes |
| `0x01DF` (479) | `KiApcNormalRoutineNop` | `SDK_IMPL` | Yes | Yes |
| `0x01F3` (499) | `XAudioRegisterRenderDriverClient` | `SDK_IMPL` | Yes | Yes |
| `0x01F4` (500) | `XAudioUnregisterRenderDriverClient` | `SDK_IMPL` | Yes | Yes |
| `0x01F5` (501) | `XAudioSubmitRenderDriverFrame` | `SDK_IMPL` | Yes | Yes |
| `0x01F7` (503) | `XAudioGetVoiceCategoryVolumeChangeMask` | `SDK_IMPL` | Yes | Yes |
| `0x01F8` (504) | `XAudioGetVoiceCategoryVolume` | `SDK_IMPL` | Yes | Yes |
| `0x01FF` (511) | `XAudioGetSpeakerConfig` | `SDK_IMPL` | **No** | **No** |
| `0x0224` (548) | `XMACreateContext` | `SDK_IMPL` | Yes | Yes |
| `0x0226` (550) | `XMAReleaseContext` | `SDK_IMPL` | Yes | Yes |
| `0x0256` (598) | `XeKeysConsolePrivateKeySign` | `SDK_IMPL` | **No** | **No** |
| `0x0257` (599) | `XeKeysConsoleSignatureVerification` | `SDK_IMPL` | **No** | **No** |
| `0x0259` (601) | `StfsCreateDevice` | `SDK_IMPL` | Yes | Yes |
| `0x025A` (602) | `StfsControlDevice` | `SDK_IMPL` | Yes | Yes |
| `0x025B` (603) | `VdSwap` | `SDK_IMPL` | Yes | Yes |
| `0x0269` (617) | `VdRetrainEDRAM` | `SDK_IMPL` | Yes | Yes |
| `0x026A` (618) | `VdRetrainEDRAMWorker` | `SDK_IMPL` | Yes | Yes |

## 4. Pandemic Engine & Middleware Architecture

Static string and section inspection of the decrypted `default.xex` PE image and extracted directory tree reveals the full technology stack of **Pandemic Studios' Pangea Engine (`Pg*`)**:

| Subsystem | Middleware / Engine Component | Evidence in `default.xex` & Extracted Tree | Recompilation / Porting Notes |
|---|---|---|---|
| **Core Engine** | Pandemic **Pangea** (`Pg*`) | PDB `Mercs2_Xenon_F.pdb` in `pangea\Build\Xbox 360\Final\`; `PgPhysicsActorTerrain`, `PgScaleform*`, `PgFaceFx*`; `SCFF` v2 `.wad` archives | Uses `cache:\$cache$\` scratch partition (`spc`, `dir`) — ensure ReXGlue VFS mounts `cache:\` to a writable directory on `/Volumes/tb2/mercenaries2-mac/data/cache`. |
| **Physics / Animation / Destruction** | **Havok 4.6.0-b2** (Physics + Animation + Behavior + FX) | `Havok-4.6.0-b2`, `hkWorld`, `hkRigidBody`, `hkMoppBvTreeShape`, `hkAnimationContainer`, `hkbDemoConfigTerrainInfo`, `hFxActor` | Heavily multithreaded physics & destruction; watch spin-waits and `Rtl*CriticalSection` contention. |
| **Video / FMV** | **Bink Video 1 (`BIKi`)** (RAD Game Tools) | Dedicated PE sections `BINK` (67 KB code), `BINKBSS`, `BINKDATA`, `.XBMOVIE`; 43 `.bik` files (~3.08 GB) in `movies/` | Recompiles natively as PPC code via ReXGlue; watch write-combined texture upload paths (`BinkTextures.cpp`) and apply Magna Carta II's FMV color/flicker handling if needed. |
| **Audio** | **Pandemic Audio Library (`PalSoundEngineXenon`)** + **XAudio1 (`XAUD`)** + **XMA** + **XMP** | `PalSoundEngineXenon.cpp`, `XAudioCreateSourceVoice`, `XAUD` v2.0.6995, `XMA*` kernel imports, `audios/*.pws` (1.01 GB) | Uses **XAudio1** (`XAUD`) rather than XAudio2, backed by `xboxkrnl` `XAudio*` + `XMA*` exports (all implemented in ReXGlue SDK). |
| **UI / HUD** | **Scaleform GFx** (Flash) | `PgScaleformStripVP.sho`, `PgScaleformGlyphVP.sho`, `GFx_DefineBitsJpeg2Loader`, `GFx_InflateWrapper`, `flash.display`, `CallFlashScriptFunction` | Renders Flash vector/glyph quads through D3D9 shaders; uses embedded **zlib 1.2.3** (`inflate`/`deflate`) and JPEG loader. |
| **Scripting** | **Lua 5.1.2** | `d:\projects\ReleaseLine\Mercs2\Lua-5.1.2\src\lstate.c`, `$Lua: Lua 5.1.2...$` | Pure C bytecode VM; recompiles cleanly as PPC. |
| **Facial Animation** | **OC3 FaceFX** | `FaceFXActor`, `PgFaceFxActorAsset`, `PgFaceFxAnimationSetAsset` | Runs on CPU; no special OS hooks. |
| **Online / Co-op** | **EA FESL** + **EA DirtySock** + **Xbox Live (`XONLINE`/`XNET`/`XHV`)** | `FeslConn`, `360FeslServiceId`, `OPTION_DIRTYSOCK_NO_AUTO_INIT`, `XNetServerToInAddr`, `XHV` VoIP | EA FESL servers are long shut down. Ensure `NetDll_XNetGetEthernetLinkStatus` / `XNetServerToInAddr` / `XNetLogon*` fail cleanly offline so boot/main menu does not stall on EA account sign-in. |
| **In-Game Ads** | **Massive Incorporated AdClient** | `CMassiveClientCore`, `CMassiveAdObject*`, `Adclient Massive Inc./`, `game:\AdClientLog.txt` | Defunct ad network; keep offline so it exits initialization immediately without blocking. |
| **Shaders** | Precompiled Xenos D3D9 shaders | `shaders.bin` (845 KB) + `D3D9`/`D3DX9` v2.0.6995 | Uses ReXGlue's Xenos -> Vulkan/MoltenVK backend (following Magna Carta II's 3x scaling, EDRAM transfer, and FMV/60 FPS patches). |

