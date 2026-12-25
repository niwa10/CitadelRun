# CitadelRun — Dogfight Q

白い双発戦闘機を操り、巨大戦艦に単機で挑む、三人称視点の3Dシューティングです。MSXglとSDCCで開発中の48 KiB ROMで、R800・V9968・Geo3D v2対応のopenMSXを想定しています。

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

## Windows Sandboxで遊ぶ

Windows Sandboxを有効にしたPCで使います。標準のopenMSXだけでは動作しません。エミュレーター、システムROM、SDKは別途用意してください。

1. このリポジトリを C:\CitadelRun に展開します。別の場所に置く場合は Play-Offline.wsb の HostFolder を input の絶対パスに変更します。
2. Geo3D対応版のopenMSX本体と付属のshare一式を input/runtime に配置します。runtime/openmsx.exe と runtime/share/extensions/geo3d.xml が必要です。
3. input/play-profile/share/machines に Panasonic_FS-A1GT_V9968.xml、同じshareのsystemromsに利用権のある fs-a1gt_firmware.rom と fs-a1gt_kanjifont.rom を配置します。
4. Play-Offline.wsb をダブルクリックします。ゲストの通信とクリップボード共有は無効です。inputを読み取り専用で共有し、ゲスト内にコピーして起動します。自動テストや録画は実行しません。Sandboxを終了するとゲスト内の変更は消えます。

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
