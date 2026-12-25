# CitadelRun — Dogfight Q

白い双発戦闘機を操り、巨大戦艦に単機で挑む、三人称視点の3Dシューティングです。MSXglとSDCCで開発中の48 KiB ROMで、R800・V9968・Geo3D v2対応のopenMSXを想定しています。

> **AIの利用について**　CitadelRunは、作者の企画とプレイ中のフィードバックをもとに、生成AI（ChatGPT／Codex）でゲームのコードや3Dモデルを生成し、改良を重ねている作品です。

![迎撃戦のゲーム画面。右上がレーダー](dogfight.png)

## 最初の出撃

迎撃機3機が時間差で接近します。敵を見失ったらQを押したまま旋回し、視界に戻ったら矢印キーで狙いを調整します。照準が緑になったところでスペースキーを押してください。敵の反撃にはレーダーの点滅を見て横移動や上昇で対応します。

1. **戦艦攻撃**　迎撃隊を突破し、小惑星を撃つか避けて接近します。側面の砲台を壊して艦尾に回り、エンジン、尾翼、艦橋を順に狙えます。
2. **採掘基地**　基地の周囲を飛びながら砲台と冷却設備を破壊し、露出した動力部を外から攻撃します。
3. **空母攻撃**　空母の周囲を旋回し、攻撃できる部位を探します。

| キー | 操作 |
| --- | --- |
| 矢印キー | 機首を上下左右に向ける |
| W / S、A / D | 上昇・下降、左右への平行移動 |
| E / F | 加速・減速。常に前進します |
| X | 平行移動の慣性を抑える |
| Q 長押し | 迎撃機への旋回を補助。射撃は手動 |
| Space | 機関砲 |
| R | 最初から再スタート |

## openMSXで起動する（Windows）

**ビルド不要です。** 同梱のゲームROMを使います。動作確認した構成は、R800搭載のPanasonic FS-A1GTにV9968とGeo3D v2を組み合わせた改造版openMSXです。標準版にゲームROMを読み込むだけでは動きません。

### 1. 初回の準備

[GitHub Releases の配布ページ](https://github.com/niwa10/CitadelRun/releases/latest) を開き、**Assets** から **CitadelRun-DogfightQ-** で始まるプレイ用ZIPをダウンロードして、すべて展開します。展開したフォルダーのうち、README.md と Play-Offline.wsb が並ぶ階層を以下では「ルート」と呼びます。

エミュレーター、専用マシン設定、システムROMは別途必要です。手元の対応環境から次の場所へコピーしてください。システムROMにはご自身が利用できるものを使ってください。

| ルートからの相対パス | 内容 |
| --- | --- |
| `input/runtime/openmsx.exe` | V9968・Geo3D v2対応版の実行ファイル |
| `input/runtime/share/` | 同じ版に付属するshare一式。`extensions/geo3d.xml` を含む |
| `input/play-profile/share/machines/Panasonic_FS-A1GT_V9968.xml` | 専用のマシン設定 |
| `input/play-profile/share/systemroms/` | `fs-a1gt_firmware.rom` と `fs-a1gt_kanjifont.rom` |
| `input/CitadelRun_ThreeOperations.rom` | 同梱のゲームROM（49,152バイト） |

### 2. 起動方法を選ぶ

**外部通信を遮断して遊ぶ場合**　Windows Sandboxを有効にし、ルートが `C:\CitadelRun` になるように配置して、**Play-Offline.wsb** をダブルクリックします。別の場所に展開した場合は、wsb内の `HostFolder` を実際の `input` フォルダーの絶対パスに変更してください。ゲストのネットワークとクリップボード共有は無効です。起動時に読み取り専用の共有フォルダーからゲームをコピーします。自動テストや録画は行いません。Sandboxを閉じるとゲスト内の変更は消えます。

**Windowsで直接遊ぶ場合**　`input` 内の **Play-DogfightQ-Fixed.cmd** をダブルクリックします。この方法では通信を遮断しません。起動ファイルはROMと同じフォルダーに置いてください。

コマンドで直接起動する場合は、ルートでコマンドプロンプト（cmd.exe）を開き、以下を実行します。

~~~bat
cd /d input
set "OPENMSX_SYSTEM_DATA=%CD%\runtime\share"
set "OPENMSX_HOME=%CD%\play-profile"
set "OPENMSX_USER_DATA=%OPENMSX_HOME%\share"
"runtime\openmsx.exe" -machine Panasonic_FS-A1GT_V9968 -ext geo3d -cart "%CD%\CitadelRun_ThreeOperations.rom"
~~~

### 3. 起動を確認する

MSXの起動後、自動で迎撃戦が始まります。画面下に白い双発機、右上にレーダー、下部に **FIGHT** が表示されたら成功です。ゲーム画面をクリックしてから、左右の矢印キーで旋回、Q長押しで追尾、Spaceで射撃を試してください。Rで最初からやり直せます。

| 症状 | 確認するところ |
| --- | --- |
| マシンや拡張が見つからない | マシン設定とgeo3d.xmlの配置を確認。shareが二重になっていないかも確認します。 |
| システムROMが見つからない | systemroms内の2ファイルがマシン設定に対応しているか確認します。 |
| 画面に「CitadelRun requires R800, V9968 and Geo3D v2.」と出る | 対応版の実行ファイル、指定マシン、`-ext geo3d` の3点を確認します。 |
| Sandboxで起動しない | Windows Sandboxが有効か、HostFolderが展開後のinputを指しているか確認します。 |

## ソースとビルド

- src/CitadelRun.c は飛行、迎撃AI、射撃、戦艦の破壊演出を担当します。
- src/CitadelRun_p0.c と missions_p0.h はROMのページ0に置く処理と作戦データです。
- src/geo3d.c と geo3d.h が描画回路との通信を担当します。
- 生成済みのモデルヘッダーを収録しています。モデルを変更するときは Python 3 で build_hull.py と build_player_mesh.py を実行します。player_ship.obj は自機の形状データです。

MSXglのWindows用SDK一式を用意し、コマンドプロンプトでリポジトリのルートから以下を実行します。SDKの場所は環境に合わせてください。

~~~bat
set "MSXGL_PATH=C:\MSXgl"
cd src
build.cmd
~~~

project_config.js のターゲットは ROM_48K です。ビルド後に out/CitadelRun.rom のサイズが49,152バイトであることと、マップでページ0が4000h未満、常駐コードと初期化データがC000h未満に収まることを確認し、input/CitadelRun_ThreeOperations.rom にコピーします。

## 検証範囲

同梱ROMはネットワーク無効のWindows Sandbox内でゲーム画面を確認し、別の自動入力試験で迎撃機3機を撃墜して小惑星帯へ移行しました。配布用にパスを変更した起動設定と、新規SDKからの再ビルドは未検証です。

ROM SHA-256: 49B8891632C782AAC043C892ED6AB59FCBE28BA6DF4DDCA2E42EA77273DBD789
