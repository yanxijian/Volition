# clients/common/

各 Client **业务 DLL** 共用的导出约定。薄 exe 通过 `GetProcAddress`（或等价）调用。

## `VolitionClientRunV1`

```c
typedef int (*VolitionClientRunFn)(int argc, char** argv);
int VolitionClientRunV1(int argc, char** argv);
```

- 符号名：`VolitionClientRunV1`（`extern "C"`，版本随符号名走；第 4 期起）
- 返回值：进程退出码（与 `main` 一致）
- DLL 内负责：`QApplication` / MPS `ClientApp` / `ContentViewFactory` / 主题等
- 薄 exe 与业务 DLL 必须同批更新（同一提交）：版本不符时薄 exe **不调用** DLL、不进 Qt

薄 exe 加载失败退出码（见 `volition_client_loader.hpp`）：

| 退出码 | 含义 |
| --- | --- |
| 2 | 非 Windows 加载器（待实现） |
| 3 | `LoadLibrary` 失败 |
| 4 | 找不到任何可识别的入口 |
| 5 | 版本不符：无 `VolitionClientRunV1`，但有旧版无版本号的 `VolitionClientRun` |

导出宏见 `volition_client_export.hpp`（按 `VOLITION_<KIND>_LIB` 定义）。
