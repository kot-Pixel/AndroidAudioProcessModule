# AndroidAudioProcessModule

Android NDK 音频 3A 处理库，对外提供纯 C API（`audio3a.h`），内部封装 WebRTC Audio Processing Module。

## 功能

| 模块 | 行为 |
|------|------|
| **HPF** | 创建后始终开启 |
| **NS** | 创建后始终开启，等级可配置 |
| **AEC** | 运行时开关，播放开始/停止时切换 |

## 目录结构

```
AndroidAudioProcessModule/
├── include/audio3a.h       # 对外唯一头文件
├── src/audio3a.cpp         # 库实现
├── WebRtcApm/              # WebRTC APM 预编译依赖
│   ├── lib/libwebrtc_audio_processing.a
│   └── include/
├── CMakeLists.txt
└── dist/                   # cmake --install 输出（生成后）
    ├── README.md
    ├── include/audio3a.h
    └── lib/
        ├── libaudio3a.so
        ├── libaudio3a.a
        └── libwebrtc_audio_processing.a
```

## 编译

依赖：Android NDK r27+、CMake 3.22+

```bash
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build
```

## 安装到 dist/

默认安装前缀为项目根目录下的 `dist/`：

```bash
cmake --install build
```

或一步构建并安装：

```bash
cmake --build build --target dist
```

## 集成方式

### 方式一：动态库（推荐）

只需 `libaudio3a.so` + `audio3a.h`，WebRTC APM 已静态链入 `.so`。

```cmake
add_library(audio3a SHARED IMPORTED)
set_target_properties(audio3a PROPERTIES
    IMPORTED_LOCATION ${DIST_DIR}/lib/libaudio3a.so)

target_include_directories(your_app PRIVATE ${DIST_DIR}/include)
target_link_libraries(your_app PRIVATE audio3a log)
```

### 方式二：静态库

需要同时链接封装层和 WebRTC APM 本体：

```cmake
target_link_libraries(your_app PRIVATE
    ${DIST_DIR}/lib/libaudio3a.a
    ${DIST_DIR}/lib/libwebrtc_audio_processing.a
    log)
```

## API 用法

```c
#include "audio3a.h"

// 创建（48k, NS VeryHigh, AEC 默认关闭）
Audio3aConfig cfg = {0};
cfg.sample_rate_hz  = 48000;
cfg.stream_delay_ms = 120;
cfg.ns_level        = AUDIO3A_NS_VERY_HIGH;
Audio3aHandle h = audio3a_create(&cfg);

// 扬声器有输出时
audio3a_set_aec_active(h, 1);
audio3a_process_render(h, speaker_pcm, 480);   // 每 10ms 一帧
audio3a_process_capture(h, mic_pcm, out_pcm, 480);

// 无扬声器输出时
audio3a_set_aec_active(h, 0);
audio3a_process_capture(h, mic_pcm, out_pcm, 480);

audio3a_destroy(h);
```

### 帧长要求

每帧必须是 **10ms** 的样本数：

| 采样率 | num_frames |
|--------|------------|
| 8000   | 80         |
| 16000  | 160        |
| 32000  | 320        |
| 48000  | 480        |

### 动态 AEC

- 检测到播放开始 → `audio3a_set_aec_active(h, 1)`
- 检测到播放停止 → `audio3a_set_aec_active(h, 0)`
- AEC 重新开启后约 0.5~1s 收敛
- 相同状态重复设置是 no-op，不会触发内部 reset

## 运行时依赖

| 链接方式 | 依赖 |
|----------|------|
| `libaudio3a.so` | `log`（Android 系统库） |
| `libaudio3a.a`  | `libwebrtc_audio_processing.a` + `log` |

## 支持采样率

8000 / 16000 / 32000 / 48000 Hz，mono，int16 PCM。
