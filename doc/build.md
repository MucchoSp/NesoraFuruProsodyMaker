# 韻律制作器のビルド

Windows x64 の Visual Studio 開発者用 PowerShell でリポジトリ直下から実行します。個別 ZIP の生成には 64 ビット版 Python 3.9 以降が必要です。

```powershell
cmake -S . -B out/build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build out/build/release --target nesora-package
```

- `NESORA_APP_COMMON` はボイスマネージャーの `shared` フォルダーです。既定は `../NesoraFuruVoiceManager/shared` です。アプリ用ヘッダー、バージョン情報と ZIP 作成ツールを参照します。
- `NESORA_SOURCE` は本体ソースです。既定は `../NesoraFuru` です。`src/NesoraCAPI.h` と `src/NesoraWave.h` を参照します。
- wxWidgets は `WX_SOURCE`（既定は `../NesoraFuruVoiceMaker/lib/wxWidgets`）、JSON ヘッダーは `JSON_INCLUDE`（既定の検索先は本体の `lib/json/include`）で指定します。配布時は本体の `lib/json/LICENSE.MIT` も使います。

配置を変更する場合は構成時に `-DNESORA_APP_COMMON:PATH=...` と `-DNESORA_SOURCE:PATH=...` を指定します。個別 ZIP は `out/dist/` に生成します。合成用 DLL は同梱せず、実行時にインストール先の `nesora` から読み込みます。
