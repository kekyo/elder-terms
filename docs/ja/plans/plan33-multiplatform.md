# plan33 elder-termsのマルチプラットフォーム対応方針を選ぶ

Linuxで利用できるデスクトップ環境を増やす場合は、現行のGTK3を維持する案が有力です。WindowsとmacOSにも対応する場合は、ランチャー、設定画面、ファイル転送画面をどこまで共通にするか、端末の描画と入力をどの部品に任せるかを分けて検討します。

3つのOSで共通の画面を作る第一候補はwxWidgetsです。端末の表示にはLinuxでboxrigのGTK3版、WindowsでWin32版を使える見込みがあります。第二候補はQt 6 Widgetsです。macOSへの対応を重視する場合は、Qt用の端末部品を3つのOSで共有する案も同じ優先度で試します。

2026年12月24日作成。elder-termsの`develop`（`c3a0f1c2`）と、同梱のboxrig 1.1.0、cardio 1.5.0のコードと公開資料を調べました。採用するGUIフレームワーク、プロセス構成、移植するOSの順序は未決定です。この計画では小さな端末アプリケーションで候補を比較し、移植方針を選ぶところまでを扱います。

## 現行の画面とGTK3の依存範囲

ランチャー、端末、ファイル転送の各アプリケーションがGTK3を使っています。共通ライブラリの`shared`には接続設定を読み書きする処理と設定画面を組み立てる処理が同居しています。[共通ライブラリのビルド定義](../../../shared/meson.build#L123-L229)

| 対象 | C/C++のソースとヘッダー | GTK/GDK関連の識別子を含むファイル |
| --- | ---: | ---: |
| shared | 162 | 66 |
| elder-terms | 16 | 8 |
| elder-terms-terminal | 75 | 24 |
| elder-terms-file-transfer | 78 | 5 |
| 合計 | 331 | 103 |

各プロジェクトの`src`と`shared/include`でGitが管理する`.c`、`.cpp`、`.h`を対象に、次の正規表現に一致するファイルを数えました。テスト、外部ライブラリ、画面定義の`.ui`は集計外です。ヘッダー経由の依存やリンク時の依存はこの件数に表れません。

```text
\b(?:gtk_|gdk_|Gtk[A-Z]|Gdk[A-Z]|GDK_|GTK_|boxrig_gtk|BoxrigGtk)
```

例えばファイル転送で該当するのは5ファイルですが、[転送ウインドウ](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp)だけで4,041行あります。[共通の設定画面](../../../shared/src/settings-widget/settings-widget.cpp)は7,197行、[端末の実行状態と表示を管理する処理](../../../elder-terms-terminal/src/terminal-runtime.cpp)は1,748行、[端末のメインウインドウ](../../../elder-terms-terminal/src/main-window.cpp)は1,733行です。いずれもファイル全体の行数です。画面を作り直す工数を見積もるときは、各ファイルで再利用できる処理も調べます。

## 端末と非同期処理に再利用できる部品

boxrigは端末への出力を解釈し、文字、色、カーソル、履歴を保持します。この処理を担うboxrig coreはウインドウシステムに依存しません。boxrigのUIモデルは端末の変化を表示先に伝えます。ローカルシェルと端末の間でデータをやり取りするのが疑似端末（PTY）です。[boxrigの構成](https://github.com/kekyo/boxrig/blob/1.1.0/docs/ja/architecture.md)・[セッションとPTY](https://github.com/kekyo/boxrig/blob/1.1.0/docs/ja/sessions.md)

cardioはC++20のコルーチンから入出力の完了を待つためのライブラリです。利用できる待機方法と、画面のイベントを処理するループとの連携方法はOSごとに異なります。

| 部品 | Linux | Windows | macOS |
| --- | --- | --- | --- |
| boxrig core | 現行版で使用 | Win32版で使用 | ビルドと動作を検証する |
| boxrigの表示と入力 | GTK3、GTK4、X11、Wayland | Win32の子ウインドウ | 同梱版にAppKit用の部品はない |
| ローカルシェル | POSIX PTY | Windowsの疑似コンソール（ConPTY） | POSIX PTYの移植範囲を調べる |
| cardio | GLibやLinuxの非同期I/Oと連携 | Win32のハンドルや非同期I/Oの完了を待機 | kqueueとCore Foundationのイベントループに対応。実験段階 |

[boxrigのWin32版](https://github.com/kekyo/boxrig/blob/1.1.0/docs/ja/platforms/win32.md)はソフトウェア描画、OpenGL、Direct3D 11のほか、日本語などの入力に使うIMEに対応しています。Windowsでは端末を親ウインドウに組み込み、ConPTYでシェルを動かすところから試せます。macOSでの主な検討事項は、文字の描画や変換中の文字の表示に使う部品です。[boxrigの対応環境](https://github.com/kekyo/boxrig/blob/1.1.0/README_ja.md#ライブラリの構成)・[cardioのWin32対応](https://github.com/kekyo/cardio/blob/1.5.0/docs/ja/win32.md)・[cardioのmacOS対応](https://github.com/kekyo/cardio/blob/1.5.0/docs/ja/apple-dispatchers.md)

## 画面の構築方法と保守の負担

工数と保守の負担は、現在のC++20の実装を基にした相対評価です。同じ機能を複数の画面に追加する手間と、OSごとに維持する部品の範囲を考慮しています。試作で測った工数はまだありません。

| 案 | 既存の画面を使える範囲 | OSごとの操作感 | 移植工数の見込み | 長期保守の負担 |
| --- | --- | --- | --- | --- |
| A. GTK3を継続 | 最も広い | Linux中心 | 中 | 大 |
| B. GTK4へ移行 | 一部を変更して再利用 | Linux中心 | 大 | 中 |
| C. wxWidgets | 端末部品を再利用できる見込み | 各OSの標準部品を利用 | 大 | 小 |
| D. Qt 6 Widgets | 周辺画面を作り直す | 各OSのスタイルを利用 | 大 | 小 |
| E. OS別のネイティブUI | Linux版を維持 | 各OS向けに個別設計 | 非常に大 | 大 |
| F. Web UI | 端末を残す構成も可能 | 共通のWeb画面が中心 | 非常に大 | 中 |
| 独自GUI | 周辺画面と部品を作り直す | 設計次第 | 極めて大 | 大 |

独自GUIではボタンや一覧などの基本部品も自分たちで保守することになるため、以下では既存の部品を使う6案を比較します。

### A・B. GTK3の継続とGTK4への移行

KDE Plasma、Xfce、Cinnamon、MATEなどでまず試すのはGTK3版です。現行版は[ホットキーの登録](../../../elder-terms/src/hotkey-backend.h#L25)にX11の機能とデスクトップ共通の登録窓口であるXDG Portalを、[システムトレイへの表示](../../../elder-terms/src/tray-backend.h#L23)にStatusNotifierItemとXEmbedを使い分けます。利用できる方式はデスクトップ環境とX11またはWaylandの組み合わせによって変わります。[ホットキーの環境別設定](../hotkeys.md)

GTK3には[Windows版](https://docs.gtk.org/gtk3/windows.html)と[macOS版](https://docs.gtk.org/gtk3/macos.html)もあります。ただし、同梱のboxrigがGTK3とGTK4のビルドに使うライブラリには、Linuxの文字入力を扱うIBus、Waylandクライアント、フォントを管理するFontconfigが含まれます。別のOSでGTKを使う場合の課題は、これらの依存をどう扱うか、GTKの実行環境をどう配布するかです。[boxrigのビルド要件](https://github.com/kekyo/boxrig/blob/1.1.0/docs/ja/building.md#ソースと依存を用意する)

GTK4にもboxrigの端末部品があります。アプリケーション側の移行対象はウインドウとコンテナ、イベント処理、ドラッグ＆ドロップ、描画、GTK3向けの画面試験です。GTKの世代を更新する目的には合いますが、後述のLinux固有の入出力やプロセス管理は別に移植する必要があります。[GTK4への移行ガイド](https://docs.gtk.org/gtk4/migrating-3to4.html)

### C. wxWidgetsで各OSの端末部品を使う

[wxWidgets](https://wxwidgets.org/about/)でランチャー、設定画面、ファイル転送画面、端末ウインドウの枠とタブを共通化します。端末の表示領域には各OSの部品を組み込める[wxNativeWindow](https://github.com/wxWidgets/wxWidgets/blob/v3.2.8/interface/wx/nativewin.h#L10-L44)を試します。

| OS | wxWidgetsの実装 | 組み込む端末部品 |
| --- | --- | --- |
| Linux | wxGTK | boxrig GTK3の`GtkWidget` |
| Windows | wxMSW | boxrig Win32の子ウインドウ（`HWND`） |
| macOS | wxOSX | AppKitの`NSView`を使う部品を新規に開発する案 |

この案の利点は、LinuxとWindowsで既存の描画方式とIME処理を活かせる見込みがあることです。試作では端末と設定画面を行き来したときの入力先、表示倍率が異なる画面への移動、タブの分離と再結合、ウインドウを閉じたときの部品の破棄を確かめます。wxWidgetsとcardioのイベント処理を連携させ、受信中もキー入力が滞らないかを測ります。

### D. Qt 6 Widgetsで端末の表示も共通化する

[Qt 6](https://doc.qt.io/qt-6/supported-platforms.html)では設定ダイアログ、ツリー、ファイル一覧、メニューを多用する現在の画面に合わせて[Qt Widgets](https://doc.qt.io/qt-6/qtwidgets-index.html)を候補にします。端末には2つの実装方法があります。

1. 既存のOS別の端末部品を子ウインドウとして組み込みます。Qtの[ウインドウ埋め込みに関する制約](https://doc.qt.io/qt-6/qwidget.html#createWindowContainer)を踏まえ、端末の上に重ねる表示と入力フォーカスの移動を試します。
2. boxrig coreとUIモデルを使ってQt用の端末ウィジェットを新たに作ります。この案をここでは`boxrig-qt`と呼びます。文字描画、IME、読み上げ、GPU描画をQt上で扱えるようにし、3つのOSで実装を共有できるかを調べます。

Qtで優先するのは後者です。macOS専用の端末部品を保守する負担がどれだけ減るかを見積もり、LinuxとWindowsで既に動いている描画や入力の機能をQtで再現する工数と比べます。

### E・F. OS別のネイティブUIとWeb UI

Linux版を維持してWindows版だけを追加する場合は、Win32で周辺画面を作る案も有力です。macOSにはAppKitとObjective-C++を使えます。各OSの機能や操作感に合わせて設計できる一方、接続設定の項目を増やすたびに3種類の画面と試験を更新する負担が生じます。

[Electron](https://www.electronjs.org/docs/latest/)などを使う案では、ReactとMUIで画面を作り、既存のC++処理にプロセス間通信（IPC）で接続します。ランチャーや設定画面に限ってWeb化し、端末には既存の部品を使う構成も候補です。ファイル転送画面や端末表示までWeb化する場合は、入力遅延、描画性能、メモリ使用量を測り直します。

## 共通化する処理とOSごとに実装する処理

画面の選択にかかわらず、設定の読み書き、接続の状態管理、マクロ、ログの内容、ファイル転送の手順をC++で共有する方針です。画面は利用者の操作を受け取り、処理の進捗や結果を表示します。端末の描画と入力、OSの入出力とデスクトップ連携はそれぞれ独立して差し替えられるようにします。

| 分ける場所 | 現在の実装と再利用する範囲 |
| --- | --- |
| 端末の状態と表示 | [TerminalRuntime](../../../elder-terms-terminal/src/terminal-runtime.cpp#L33-L75)は端末本体、UIモデル、通信とGTKのウインドウやスクロール部品をまとめて保持しています。端末本体と通信を維持したまま表示先を交換できるようにします。 |
| 設定とキー入力 | [SettingsStore](../../../shared/include/elder-terms/settings/settings-store.h#L133)の設定値と継承規則を共有します。[KeyBinding](../../../shared/include/elder-terms/key-binding.h#L20)が保持するGDKのキー値と修飾キーは、画面側で共通の表現に変換します。 |
| 通信路 | [TerminalTransport](../../../elder-terms-terminal/src/terminal-transport.h#L32)の読み書き、行列数の変更、切断の操作を活かします。シリアルポートを渡すときのファイル記述子など、OSで型が異なる部分を分けます。 |
| ファイル転送 | [RemoteFileClient](../../../elder-terms-file-transfer/src/file-transfer/remote-file-client.h#L208)の共通操作と転送の判断を活かします。[転送処理](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-engine.cpp#L8-L46)が参照するローカルファイルの属性や権限はOS別に扱います。 |
| デスクトップ連携 | ホットキーとトレイの既存の切り替えを活かし、各OSで利用できる機能を画面に伝えます。 |

現在のビルドでは[共通ライブラリ](../../../shared/meson.build#L1-L13)がGTK3、X11、Wayland、libudevを要求し、[cardioのビルド設定](../../../meson.build#L214-L224)でLinuxの非同期I/O機能であるio_uringを有効にしています。共通処理だけをビルドできるように、依存ライブラリと配布するファイルを対象OSごとに選びます。

次の表はOS別に検討する実装候補です。既存の処理と同じ通知、キャンセル、終了時の動作を実現できるかは、機能ごとに試します。

| 機能 | 現行Linux版 | Windowsの候補 | macOSの候補 |
| --- | --- | --- | --- |
| [TCP接続](../../../shared/src/connection-runtime/tcp-connector.cpp#L104-L142)と[ログ書き込み](../../../elder-terms-terminal/src/terminal-log.cpp#L74-L145) | io_uring | OVERLAPPED I/O、I/O完了ポート | ソケットの準備通知にkqueue。ファイル書き込みは別途検証 |
| [ローカルシェルと子プロセスの終了監視](../../../elder-terms-terminal/src/terminal-connection.cpp#L884) | POSIX PTY、pidfd | ConPTY、プロセスハンドル | POSIX PTY、kqueue |
| [SSHの通信と処理要求の通知](../../../shared/src/connection-runtime/ssh/ssh-channel-connection.cpp#L119-L151) | epoll、eventfd | Win32イベント | kqueue |
| [シリアル通信](../../../elder-terms-terminal/src/terminal-serial-transport.cpp)と[機器の検出](../../../shared/src/serial-device-event-monitor.cpp) | termios、libudev | COMポート、SetupAPI | termios、IOKit |
| [ランチャーの制御](../../../elder-terms/src/control-socket.cpp)と[端末間の通信](../../../elder-terms-terminal/src/terminal-dock-bus.cpp#L51) | Unixドメインソケット、D-Bus | 名前付きパイプ | Unixドメインソケット、XPC |
| [デスクトップ全体のホットキー](../../../elder-terms/src/hotkey-backend.cpp) | X11、XDG Portal | RegisterHotKey | macOSで登録できるキーと制約を調べる |
| [実行ファイルの場所](../../../elder-terms/src/main-window.cpp#L17) | `/proc/self/exe` | Win32 API | DarwinのAPI |

## 動作中のタブを別ウインドウへ移す方法

端末を別ウインドウに移した後も、同じシェルやSSH接続で入力を続けられることが目標です。現在は端末の画面や履歴、未送信データなどを保存したチェックポイントと、通信路を指すファイル記述子を別プロセスへ渡します。ローカルシェルのPTYを直接読み書きするのは移動先のプロセスです。SSHでは認証済みの接続を元のプロセスに残し、移動後の通信を中継します。[現在の引き渡しデータ](../../../elder-terms-terminal/src/terminal-dock-bus.h#L9-L45)・[plan30の移動前後の測定](./plan30-terminal-tab-docking.md#L143-L156)

| 方式 | 移動時の処理 | 利点と負担 |
| --- | --- | --- |
| 現行の複数プロセス | 移動先で端末を復元し、通信路を引き渡すか中継する | プロセス障害の影響を分けられる。通信路ごとに引き渡し方法が必要になる |
| 1プロセスで複数ウインドウ | 同じセッションを維持し、表示先を変更する | 通信路を渡す必要がなくなる。プロセスが終了すると全ウインドウに影響する |
| セッション管理専用のプロセス | 通信の所有者を固定し、表示先との接続を切り替える | 画面の寿命と通信を分けられる。通常の入出力にもIPCが加わる |

移植しやすさを優先する場合は、まず同一プロセス内の移動を試します。参考にするのはboxrigの[同じConPTYセッションを2つのウインドウ間で移す例](https://github.com/kekyo/boxrig/blob/1.1.0/examples/win32/transfer.c)です。[Win32の移設条件](https://github.com/kekyo/boxrig/blob/1.1.0/docs/ja/platforms/win32.md#L82-L102)では、移動元と移動先のウインドウを同じプロセスの同じUIスレッドで作る必要があります。Windowsで別プロセスへ通信路を引き渡す方法は未検証です。

## 比較の進め方と各段階の完了条件

### 33.1 現行のLinux版で比較の基準を記録する

X11とWaylandで同じ接続設定を使い、ローカル端末、SSH、SFTPを操作します。ホットキーとトレイはデスクトップ環境ごとに利用できた方式を記録します。

測定の基にするのは[入力遅延の調査](./plan11-terminal-input-latency.md)と[タブ移動の性能試験](../../../elder-terms-terminal/tests/terminal-docking-performance.mts)です。キー入力から表示までの時間と、シェルから端末への問い合わせが往復する時間を別々に測ります。

同じ操作を再現できる設定、入力データ、機器、表示倍率、測定方法と結果を残し、Linux内で対応できる課題と他のOSへの移植に必要な課題を区別できれば完了です。

### 33.2 GTK3版で端末の状態と表示先を分ける

最初の成果物は、ローカルシェルの出力を受信しながら表示先を交換できる小さな端末アプリケーションです。既存のGTK3版を動かせる状態に保ち、端末本体と通信を管理する部分からGTKの表示部品を分けます。設定の読み書きとキーの変換も同じ端末で試します。

表示先の交換後も同じシェルで履歴を参照でき、日本語の入力、コピーと貼り付け、行列数の変更が動作することを確かめます。交換に失敗したときは元の表示先で入力を続けられ、既存のGTK3版でも同じ操作ができれば完了です。

### 33.3 wxWidgetsで既存の端末部品を組み込む

まずLinuxでboxrig GTK3を組み込んだ端末を動かし、次にWindowsで同じ画面からboxrig Win32とConPTYを使います。どちらも単独の端末を開ける段階で試験し、その後に2つのウインドウ間での移動を加えます。

macOSで最初に試すのはboxrig coreのビルドとPTYの入出力です。シェルの出力を解釈できる段階で、AppKitでの表示や入力に新たに必要な処理を特定します。

各環境で実際に操作できた範囲を記録し、IMEの変換と確定、フォーカスの復帰、表示倍率の変更、移動後の入出力について、既存部品で扱えた部分と追加実装が必要な部分を切り分けられれば完了です。部品の組み込みが成立しない場合は再現手順と原因を残します。

### 33.4 Qt 6 Widgetsで同じ操作を試す

Qt用の端末ウィジェットで共通の受信データを表示してから、シェルに接続して33.3と同じ操作を試します。ネイティブ部品を埋め込む案との比較項目は、端末の上に重ねる表示とフォーカスの挙動です。macOSでは特に、Qtで共有できる描画とIME処理の範囲を調べます。

各候補で同じ文字列、フォント、行列数、出力量を使い、入力遅延、大量出力時の描画、メモリ使用量と画面の読み上げを比較します。各OSで動いた範囲、再現した制約、未検証の項目を区別し、OS別に保守する処理を示せれば完了です。

### 33.5 タブ移動と通信の構成を選ぶ

ローカル端末とSSH端末をそれぞれ別ウインドウに移して戻し、移動の前後で同じセッションを操作します。[SSHとSFTPの既存試験](../../../elder-terms-terminal/tests/terminal-docking-ssh.mts)に合わせ、移動前に開いたSFTP画面で移動後にも転送を続けられるかを確かめます。

現行方式と同一プロセス方式で、移動中の入力停止時間、受信の欠落や重複、失敗時の復帰、ウインドウを閉じたときの影響を比較します。専用プロセスが必要な場合は中継による遅延も測ります。各方式で通信を維持できる条件と障害の影響範囲を示せれば完了です。

## 計画全体の完了条件

最終成果物は、対象とするデスクトップ環境とOSごとに、周辺画面、端末の描画と入力、通信の所有者、OS固有の処理をどう組み合わせるかを記した比較表です。既存部品を優先する場合とmacOSを含めて画面を共通化する場合の両方について、試作の結果に基づき採用または見送りの理由を示します。未検証の組み合わせには判断に必要な試験を明記します。

実装を伴う段階では利用者から見える動作を先に試験にし、変更前の失敗と変更後の成功を確認して段階ごとにコミットします。タブ移動や入力中の表示は録画でも照合します。

既存のLinux版の完了条件は、警告なくビルドでき、`make test`で全体試験が通ることです。Windows版とmacOS版は実機で確認した機能と試作に残った課題を分けて記録します。
