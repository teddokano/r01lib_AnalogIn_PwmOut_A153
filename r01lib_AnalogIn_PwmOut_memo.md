# r01lib: AnalogIn / PwmOut 実装メモ

FRDM-MCXA153向け、Mbed互換AnalogIn/PwmOutクラスの設計方針まとめ。
ゴールはArduino IDE/SDK対応（`mcx-arduino-core`）。A153を他ボードより優先。

## 参考にした実装

`teddokano/ichigojam-firm` の `zephyr-m4` ブランチ、
`IchigoJam_Z/src/ichigojam-io.h` および `IchigoJam_Z/boards/frdm_mcxa153.overlay`。
Zephyrドライバだが、チャンネル/ピンのハードウェア的対応関係は
MCUXpresso SDK直叩きでも流用できる。

## AnalogIn

### ピン/チャンネル対応（LPADC0）

| ANA()  | Logical pin | Physical pin | channel_id | input_positive |
|--------|-------------|--------------|------------|-----------------|
| ANA(1) | A0          | P1_10        | 0          | 8               |
| ANA(2) | A1          | P1_12        | 1          | 10              |
| ANA(3) | A2          | P1_13        | 2          | 11              |
| ANA(4) | A3          | P2_0         | 3          | 0               |

- リファレンス電圧: VDDA
- 分解能: 12-bit

### 設計方針

- 複数`AnalogIn`インスタンスでLPADC0を共有する。ペリフェラル初期化
  (`LPADC_Init` + 校正)は最初のインスタンスのみ実行、参照カウントで管理
  （`Serial::_register_instance()`と同じパターン）。
- `read()`は都度シングルショット変換方式（チャンネル選択→ソフトウェア
  トリガ→変換完了ポーリング→結果読み出し）。状態を持ち越さないため、
  複数インスタンス間で競合しない。
- `read()`はブロッキング（ポーリング待ち）。ISRコンテキストから呼ばない。
- **要確認**: LPADCは初回校正(auto calibration)が必要な機種が多い。
  `LPADC_Init`後に校正シーケンスが要るか、SDKドキュメント/サンプルで
  要確認（IchigoJam-Z=Zephyrドライバ側では校正の要否が不明）。

### API（Mbed互換）

```cpp
AnalogIn ain( A0 );
float    v   = ain.read();      // 0.0 - 1.0
uint16_t v16 = ain.read_u16();  // 0 - 0xFFFF
// operator float() で暗黙変換も可
```

ヘッダ: `AnalogIn.h`（添付、`.cpp`は未実装）

## PwmOut

### ピン/submodule対応（FlexPWM0）

| Port | Physical pin | submodule | Channel |
|------|--------------|-----------|---------|
| 1    | P3_6         | sm0       | A       |
| 2    | P3_7         | sm0       | B       |
| 3    | P3_8         | sm1       | A       |
| 4    | P3_9         | sm1       | B       |
| 5    | P3_10        | sm2       | A       |
| 6    | P3_11        | sm2       | B       |

専用PWMピンのため、ランタイムpinmux切替は不要（RP2040と異なる）。

### 設計方針

- **period()はsubmodule単位で共有**（chA/chBは周期共有、duty独立）。
  これはハードウェア制約でありバグではない。エラーチェックや排他制御は
  入れず、「後勝ち」仕様としてヘッダコメントに明記する
  （Mbedの実機HALでの共有タイマー扱いと同じ方針）。
- FlexPWM0モジュールのFault Disable設定は最初にモジュールへ触れる
  インスタンスが一度だけ実行（参照カウント方式、Serialのクロック初期化
  と同パターン）。
  **要確認**: FlexPWMは初期状態でFault入力がPWM出力を無効化している
  ことが多い。`PWM_SetupFaults`相当を明示的に解除しないと「設定は通るが
  出力が出ない」状態になりやすい。実装時に最優先で確認。
- `~PwmOut()`はdutyを0にするのみ。ピンをGPIOに戻す等はしない
  （Mbedの`pwmout_free()`と同程度のスコープ）。
- PWM周波数の上下限は、FlexPWMのプリスケーラ/クロックから導かれる
  実際の設定可能範囲でクランプする（IchigoJamの`PLEN_MAX`相当の考え方）。

### API（Mbed互換）

```cpp
PwmOut pwm( D5 );
pwm.period_ms( 20 );
pwm.write( 0.5f );   // 50% duty
// pwm.pulsewidth_us(), operator=(float), operator float() も用意
```

ヘッダ: `PwmOut.h`（添付、`.cpp`は未実装）

## Arduino対応（mcx-arduino-core）で決めるべきこと

- `analogRead(pin)`/`analogWrite(pin, value)`は、内部で`AnalogIn`/
  `PwmOut`インスタンスを静的配列にキャッシュするラッパーとして実装
- `analogWrite()`のデューティは Arduino標準の0-255(8bit) →
  r01libの`PwmOut::write()`は0.0-1.0(float)。`value/255.0f`変換が必要
- `analogRead()`の分解能: 標準10bit(0-1023)のまま(`>>2`変換)にするか
  `analogReadResolution()`的な可変対応にするか要決定
- グローバル宣言時の初期化順序（`init_mcu()`より前にコンストラクタが
  走る問題）は、Serial/Wire/SPIで解決済みのパターンを踏襲

## Claude Codeで作業を始める際の指示

- フォルダはA153の現行r01libが動作する環境。ここでClaude Codeを起動して続きを進める。
- **最初にやること**: LPADCの校正要否と、FlexPWMのFault Disable設定を、
  SDKドキュメント/サンプルコードで確認してから実装に入る（このメモの
  「要確認」項目のうち最優先の2点）。
- 実装は`AnalogIn.h`/`PwmOut.h`（本メモに添付済み）に対応する`.cpp`を、
  ローカルにある実際のMCUXpresso SDKヘッダ(`fsl_lpadc.h`/`fsl_pwm.h`)を
  見ながら書く。
- スタイル/初期化パターンは既存の`Serial.cpp`をリファレンスにし、
  クロック初期化・`panic()`呼び出し方などを揃える。
- ファイルの配置は、現在の配布方式（ターゲット別ビルドライブラリ＋
  `app_template`）に合わせる。

## その他、実装前に要確認

- `io.h`にAnalogIn/PwmOut用の論理ピン名(`A0`-`A3`, PWM対応ピン)を追加する
  必要あり（現状未定義）
- 未対応ボード(C444/A156/N236/N947)での扱い: 今回はA153専用実装として
  スコープを絞り、`#if defined(CPU_MCXA153VLH)`以外はコンパイル対象外
  とする方針で良さそうか要判断
- 現在の管理・配布方式は「ターゲットごとにビルドしたライブラリ」＋
  「アプリケーション側(`app_template`)プロジェクト」の組。
  （`gen_multiboard_projects_v3.py`のBuild Configuration統合方式は
  問題があり不採用済み）。以下を確認:
  - A153向けにビルドするr01libライブラリに`AnalogIn.o`/`PwmOut.o`が
    正しく含まれるか（ライブラリのビルド設定/Makefile/プロジェクト
    設定にソース追加が反映されているか）
  - `app_template`側のインクルードパス/リンク設定が、新しいヘッダ
    (`AnalogIn.h`/`PwmOut.h`)を問題なく参照できるか
  - ヘッダの配置場所を既存の`Serial.h`等と揃える
- `.cpp`実装時は、実際のMCUXpresso SDKヘッダ(`fsl_lpadc.h`/`fsl_pwm.h`)
  の関数シグネチャをローカル環境で確認しながら書く
  （このチャットの環境にはSDKがベンダリングされておらず未確認）

## 実装状況 (Claude Code, 2026-08-10)

`AnalogIn.cpp` / `PwmOut.cpp` を実装済み。ローカルの
`SDK_25_12_00_FRDM-MCXA153`（`~/dev/vsc_mcux/sdk/`）の公式サンプル
(`examples/driver_examples/lpadc/polling`, `.../pwm`) と
`MCXA153_features.h` を突き合わせて「要確認」項目を検証し、以下2点の
誤りをこのボード向けに修正した（別プロジェクトの先行実装 `r01lib_AnalogIn`
に同じミスがあったため、流用せず修正）:

- **LPADC**: VDDA基準電圧は `kLPADC_ReferenceVoltageAlt3`（`Alt1`ではない。
  Alt1/2/3はチャンネルの番号に過ぎずボード配線依存）。`powerLevelMode`は
  `Alt1`が最低消費電力(最低性能)、`Alt4`が最高性能（Alt1が「最高精度」という
  のは誤り）。校正は`FSL_FEATURE_LPADC_HAS_CTRL_CAL_REQ`でガードして
  `LPADC_DoAutoCalibration()`が必要（A153では有効）。
  `FSL_FEATURE_LPADC_FIFO_COUNT`がA153では`1`のため、`LPADC_GetConvResult()`
  はFIFOインデックス引数なしの2引数版、FIFOリセットは`LPADC_DoResetFIFO()`
  （末尾に`0`が付かない版）を使う。
- **FlexPWM**: `FSL_FEATURE_PWM_FAULT_CH_COUNT`はA153では`1`
  （`kPWM_faultchannel_0`のみ存在）。SDKドキュメントに「リセット時に
  DISMAPの全ビットがセットされる」とあり、これは初期状態で全FAULTx入力が
  出力を無効化する側に倒れていることを意味する。FAULT入力ピンは本設計では
  未使用のため、サブモジュール初回使用時に`PWM_SetupFaultDisableMap(...,
  value=0)`をchA/chB両方に対して呼び、明示的に解除している
  （メモが懸念していた「出力が出ない」問題の実体）。

設計判断（ヘッダのAPIから逆算）:
- `PwmOut`は`PWM_SetupPwm()`の整数%dutyでは分解能が足りないため、初回の
  OUTEN/極性/フォルト状態設定にのみ使い、以降の`period()`/`write()`は
  生カウント値ベースの`PWM_UpdatePwmPeriodAndDutycycle()`（16bit精度）を
  使用。プリスケーラは`period()`のたびに1〜128の範囲で自動選択し直す
  （PWM周波数の上下限クランプもこの範囲から算出）。
- `AnalogIn`はチャンネルごとに専用LPADC CMDレジスタ(CMD1〜CMD4)を割り当て、
  `read()`のたびにトリガ0の向き先だけ切り替える設計（sibling実装と同方針）。

`io.h`（`CPU_MCXA153VLH`ブロック）に`PWM1`〜`PWM6`（`P3_6`〜`P3_11`）の
論理ピン名を追加、`r01lib.h`に`AnalogIn.h`/`PwmOut.h`を追加。
`fsl_lpadc.c`/`.h`は未ベンダリングだったため`drivers/`に追加（公式SDKと
diffなし一致を確認済み）。`fsl_pwm.c`/`.h`は追加済みのものをそのまま使用。

**未検証**: このセッションの環境にはARMクロスコンパイラが無く、実機ビルド
未確認。MCUXpresso IDEでのビルド・実機での`read()`/`write()`動作確認が
次のステップ。

**→ 2026-08-10 実機確認済み**: `AnalogIn` A0〜A3で正確な電圧表示を確認
（下記の2件の修正後）。

**→ 2026-08-10 `PwmOut`実機確認済み**: `test_PwmOut_FRDM_MCXA153`
（`_r01lib_frdm_mcxa153/source/r01lib/PwmOut.cpp`のテストプログラム、
`test_PwmOut_FRDM_MCXA153/source/main.cpp`）をロジックアナライザで確認。
sm0を共有するPWM1/PWM2の周期(エッジ間隔)が一致することを確認済み
（`period()`のsubmodule単位共有という設計通りの挙動）。

**既知の潜在バグ（未修正、今回は非顕在化）**: `PwmOut::apply()`は
呼び出したチャネル自身のduty register(`VAL3`/`VAL5`)しか更新しない。
片方のチャネルが`period()`でsubmoduleのprescalerクラスを変える
(`PWM_SetClockMode()`が呼ばれる)と、もう片方のチャネルのduty register
は「古いprescaler基準の絶対tick値」のまま新しい周期と比較されることになり、
2つの周期のtickスケールが大きく異なる組み合わせだとduty%が壊れる
（最悪、常時ON/OFFに張り付く）可能性がある。今回のテスト(20ms→5ms)は
`apply()`のprescaler探索が「65535 tick上限ギリギリまで使う」ため両方とも
tick値が近い値(~60000)に収束し、たまたまduty%がほぼ正しく保たれた。
体系的に直すなら、`period()`実行時に同一submoduleの「触っていない方の
チャネル」のduty registerも新しい周期基準で再計算して書き直す必要がある
（そのためには相手チャネルの`_pulse_us`を参照できる仕組みが要る）。

**→ r01lib v0.42.0で解消済み（2026-12-05 コードで確認）**: v0.42.0の`PwmOut`は
周期とパルス幅をsubmodule単位の共有状態(`SubmoduleState`)に保持し、
`apply()`が使用中の両チャネルの`VAL3`/`VAL5`を現在のprescaler基準で毎回
書き直す（「the one this PwmOut isn't on keeps its pulse width」）。
上で提案した方針そのものの実装。実機でこのケースを狙った確認はまだしていない。

## 実機デバッグでの修正 (ユーザー側ビルド・デバッグ実施)

- **ビルドエラー**: `fsl_lpadc.c`が`MSDK_REG_SECURE_ADDR`未定義でコンパイル
  エラー。新しめのSDK世代の`fsl_lpadc.c`をコピーしたが、このプロジェクトの
  `fsl_common_arm.h`はこのマクロ追加前の版だったのが原因。
  当初は共通ヘッダ`fsl_common_arm.h`にupstreamの非CMSE版定義
  （`(x)`の恒等マクロ）を追加して解決したが、これを必要とするのは
  `fsl_lpadc.c`だけ（他ドライバでは未使用と確認済み）なので、影響範囲を
  絞るため`fsl_common_arm.h`は元のベンダー版に戻し、代わりに
  `fsl_lpadc.h`側（`#include "fsl_common.h"`直後）に`#ifndef`ガード付きで
  同じ定義を追加する形に修正済み。`fsl_common_arm.h`は無改造のまま。
  他に`fsl_lpadc.c`/`.h`が参照する新世代シンボル(OFSTRIM_A/B, dual-FIFO,
  ALTB channel等)は全てMCXA153では機能マクロにより無効化される分岐内で
  あることを確認済み、実害なし。
- **起動ハング (main()に到達しない)**: グローバル`AnalogIn`インスタンスの
  静的初期化中、`AnalogIn::_acquire_peripheral()` → `LPADC_DoAutoCalibration()`
  → `LPADC_FinishAutoCalibration()`の`while(GCC[0].RDY待ち)`で無限ループ。
  原因は`_acquire_peripheral()`がLPADC0のバスクロック(`kCLOCK_GateADC0`)
  しか有効化しておらず、**変換クロック(ADCK)のクロックソースを一度も
  アタッチしていなかった**ため、変換/校正サイクルが実行されず完了フラグが
  一切立たなかったこと。公式サンプル
  (`driver_examples/lpadc/polling/hardware_init.c`)通りに
  `CLOCK_SetClockDiv(kCLOCK_DivADC0, 1u)` + `CLOCK_AttachClk(kFRO12M_to_ADC0)`
  を`LPADC_Init()`前に追加して解決（[AnalogIn.cpp](_r01lib_frdm_mcxa153/source/r01lib/AnalogIn.cpp)）。

## PWMピン名の変更 (2026-08-10, ユーザー指示)

`io.h`の論理ピン名を、基板上のコネクタの向きに合わせて`PWM1`〜`PWM6`から
`PWM0`〜`PWM5`（物理ピン順とは逆順）に変更:

| 旧名 | 新名 | 物理ピン | submodule | channel |
|------|------|----------|-----------|---------|
| PWM1 | PWM5 | P3_6     | sm0       | A       |
| PWM2 | PWM4 | P3_7     | sm0       | B       |
| PWM3 | PWM3 | P3_8     | sm1       | A       |
| PWM4 | PWM2 | P3_9     | sm1       | B       |
| PWM5 | PWM1 | P3_10    | sm2       | A       |
| PWM6 | PWM0 | P3_11    | sm2       | B       |

`io.h`、`PwmOut.cpp`のピンテーブル、`PwmOut.h`のドキュメント表、
`test_PwmOut_FRDM_MCXA153/source/main.cpp`を対応させて更新。

**この過程で発見した既存の名前衝突バグ**: `_r01lib_frdm_mcxa153/source/r01device/led/LEDDriver.h`
は`PCA9955B`等のLED駆動チップ用に`enum reg_num { ..., PWM0, PWM1, ..., PWM5(〜PWM15), ... }`
をクラス内に3箇所持つ。同ヘッダは先頭で`r01lib.h`(→`io.h`)を include するため、
`io.h`の`#define PWM0`〜`PWM5`が有効なままこれらの`enum`を通過し、
プリプロセッサによる文字列置換で`enum`のエントリ名が意図しないもの
（`io.h`側のピン定数）にすり替わる。C++的には構文エラーにならず
コンパイルは通ってしまうため、`PCA9955B`等を使うコードが黙って
間違ったレジスタアドレスに書き込む可能性がある、危険な潜在バグだった。

同ヘッダには元々`CPU_MCXN947VDF`/`CPU_MCXN236VDF`向けに同種の衝突を
避ける`#undef PWM0`/`#undef PWM1`のガードが既にあった（"To avoid name
conflicts with MCXN947_cm33_core0.h"）ため、同じパターンを踏襲して
`CPU_MCXA153VLH`の分岐を追加し、`PWM0`〜`PWM5`を`#undef`して解決。

## このリポジトリの位置付け (2026-12-05)

このリポジトリはA153向けにAnalogIn/PwmOutを実装・実機確認するための実験用で、
ここでの成果はすでに本流に取り込まれている。今後の開発・修正は本流で行う。

- **本流**: `teddokano/r01lib`の`v0.42.0`。mcx-arduino-coreのr01libを取り込み、
  AnalogIn/PwmOutは5ターゲット全て(A153/A156/N236/N947/C444)に対応済み。
  ここにある`_r01lib_frdm_mcxa153/source/r01lib/`のコピーより新しい。
- **プロジェクト生成**: `teddokano/r01lib_prj_generator`(旧名`r01lib_prj_builder`)が
  r01libをsubmoduleとして使う。AnalogIn/PwmOutのテストは
  `source_files/general_tests/z_r01lib_test_AnalogIn`・`z_r01lib_test_PwmOut`
  (全ターゲット対応版)。
- **ここに残した未コミット変更**: A153専用ガード(`#if defined(CPU_MCXA153VLH)`)と
  `io.h`のPWM0〜PWM5の並べ替えは、v0.42.0に取って代わられたため
  `git stash`に退避した(`git stash list`で確認可能)。`io.h`の並べ替えは
  v0.42.0にも同じ順で入っている。
