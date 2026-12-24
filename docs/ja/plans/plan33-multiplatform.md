# plan33 elder-termsのマルチプラットフォーム対応計画

当面の対象はLinuxとWindowsです。LinuxではX11とWaylandの両方で現在の画面配置と操作感を保ちます。Windowsではローカル端末から始め、接続設定、通信、ファイル転送の順に使える機能を増やします。

画面を共通化する第一候補はwxWidgetsです。まずLinuxで既存のGTK3部品を組み込み、ランチャー、設定画面、ファイル転送画面を順に共通の部品へ置き換えます。端末の描画と入力にはLinuxでboxrigのGTK3版、WindowsでWin32版を試します。

macOSへの移植は将来の課題です。今回の実装では、端末の表示先、入出力、プロセス管理、デスクトップ連携をOSごとに差し替えられるようにします。macOS版の開発とQt 6 Widgetsの比較試作は、今回の完了条件から外します。

2026年12月24日作成。調査対象はelder-termsの`develop`（`c3a0f1c2`）と、boxrig 1.1.0、cardio 1.5.0などの同梱ライブラリです。

実装後の状況は[移植記録](./plan33-implementation.md)と[Linux版の比較基準](./plan33-linux-baseline.md)にまとめました。

Linuxで既存の設定画面をwxWidgetsに組み込むと、[16条件のすべてでGTK3版と配置が一致](#wxgtkで現行の画面配置をどこまで保てるか)しました。

Windows向けの事前調査で課題になったのは、[libdsmの警告とlibnfsのAPI差異](#windows向けの外部ライブラリの調査)です。[移植の第6段階](#移植の順序と各段階の完了条件)で対処しました。ビルド方法とWineでの転送結果は、移植記録の[SMB1](./plan33-implementation.md#smb1のワーカー)と[NFS](./plan33-implementation.md#nfsのバージョンとファイル作成)で確認できます。

## 現行の画面とGTK3の依存範囲

GTK3を使うアプリケーションはランチャー、端末、ファイル転送の3つです。共通ライブラリの`shared`には、接続設定の読み書きと設定画面の組み立ての両方が含まれます。[共通ライブラリのビルド定義](../../../shared/meson.build#L123-L229)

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

[boxrigのWin32版](https://github.com/kekyo/boxrig/blob/1.1.0/docs/ja/platforms/win32.md)はソフトウェア描画、OpenGL、Direct3D 11のほか、日本語などの入力に使うIMEに対応しています。Windowsで最初に試すのは、端末を親ウインドウに組み込んでConPTYでシェルを動かす構成です。macOSでの主な検討事項は、文字の描画や変換中の文字の表示に使う部品です。[boxrigの対応環境](https://github.com/kekyo/boxrig/blob/1.1.0/README_ja.md#ライブラリの構成)・[cardioのWin32対応](https://github.com/kekyo/cardio/blob/1.5.0/docs/ja/win32.md)・[cardioのmacOS対応](https://github.com/kekyo/cardio/blob/1.5.0/docs/ja/apple-dispatchers.md)

## 画面の構築方法と保守の負担

工数と保守の負担は、現在のC++20の実装を基にした相対評価です。同じ機能を複数の画面に追加する手間と、OSごとに維持する部品の範囲を考慮しています。試作で測った工数はまだありません。

| 案 | 既存の画面を使える範囲 | OSごとの操作感 | 移植工数の見込み | 長期保守の負担 |
| --- | --- | --- | --- | --- |
| A. GTK3を継続 | 最も広い | Linux中心 | 中 | 大 |
| B. GTK4へ移行 | 一部を変更して再利用 | Linux中心 | 大 | 中 |
| C. wxWidgets | Linuxの試作で既存の設定画面を表示。端末部品は未検証 | 各OSの標準部品を利用 | 大 | 小 |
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

[wxWidgets](https://wxwidgets.org/about/)でランチャー、設定画面、ファイル転送画面、端末ウインドウの枠とタブを共通化します。各OSの部品を子ウインドウとして組み込めるのが[wxNativeWindow](https://github.com/wxWidgets/wxWidgets/blob/v3.2.4/interface/wx/nativewin.h#L10-L44)です。部品を破棄する責任をアプリケーションとwxWidgetsのどちらが持つかは、組み込み時に決めます。

| OS | wxWidgetsの実装 | 組み込む端末部品 |
| --- | --- | --- |
| Linux | wxGTK | boxrig GTK3の`GtkWidget` |
| Windows | wxMSW | boxrig Win32の子ウインドウ（`HWND`） |
| macOS | wxOSX | AppKitの`NSView`を使う部品を新規に開発する案 |

この案の利点は、LinuxとWindowsで既存の描画方式とIME処理を活かせる見込みがあることです。試作では端末と設定画面を行き来したときの入力先、表示倍率が異なる画面への移動、タブの分離と再結合、ウインドウを閉じたときの部品の破棄を確かめます。wxWidgetsとcardioのイベント処理を連携させ、受信中もキー入力が滞らないかを測ります。

### D. Qt 6 Widgetsで端末の表示も共通化する

[Qt 6](https://doc.qt.io/qt-6/supported-platforms.html)の候補は、設定ダイアログ、ツリー、ファイル一覧、メニューを多用する現在の画面に適した[Qt Widgets](https://doc.qt.io/qt-6/qtwidgets-index.html)です。端末の実装方法を2つ検討しました。

1. 既存のOS別の端末部品を子ウインドウとして組み込みます。Qtの[ウインドウ埋め込みに関する制約](https://doc.qt.io/qt-6/qwidget.html#createWindowContainer)を踏まえ、端末の上に重ねる表示と入力フォーカスの移動を試します。
2. boxrig coreとUIモデルを使ってQt用の端末ウィジェットを新たに作ります。この案をここでは`boxrig-qt`と呼びます。文字描画、IME、読み上げ、GPU描画をQt上で扱えるようにし、3つのOSで実装を共有できるかを調べます。

Qtは第二候補として残します。wxWidgetsで端末の組み込みに解決困難な問題が見つかったときや、macOSへの移植に着手するときに再検討します。Qtで優先するのは後者です。macOS専用の端末部品を保守する負担がどれだけ減るかを見積もり、LinuxとWindowsで既に動いている描画や入力の機能をQtで再現する工数と比べます。

比較に使う文字列、フォント、行列数、出力量は全候補で共通です。シェルを操作し、入力遅延、大量出力時の描画、メモリ使用量を比べます。端末の上に重ねた表示、フォーカスの移動、IME、画面の読み上げも確認の対象です。

### E・F. OS別のネイティブUIとWeb UI

Linux版を維持してWindows版だけを追加する場合は、Win32で周辺画面を作る案も有力です。将来macOSではAppKitとObjective-C++を使えます。各OSの機能や操作感に合わせて設計しやすい一方、3つのOSに対応した後は接続設定の項目を増やすたびに3種類の画面と試験の更新が必要です。

[Electron](https://www.electronjs.org/docs/latest/)などを使う案では、ReactとMUIで画面を作り、既存のC++処理にプロセス間通信（IPC）で接続します。ランチャーや設定画面に限ってWeb化し、端末には既存の部品を使う構成も候補です。ファイル転送画面や端末表示までWeb化する場合は、入力遅延、描画性能、メモリ使用量を測り直します。

## wxGTKで現行の画面配置をどこまで保てるか

### 既存のGTK3部品を組み込んだ結果

リポジトリ外の検証プログラムで、[ランチャーの画面定義](../../../elder-terms/src/main-window.ui#L64-L129)と[実際の設定ウィジェット](../../../shared/src/settings-widget/settings-widget.cpp#L6455-L6507)を読み込みました。接続設定は[ランチャーと同じ初期値](../../../elder-terms/src/main.cpp#L2871-L2892)で、表示された設定タブは8枚です。

同じ画面をGTK3のウインドウとwxGTK 3.2.4のウインドウで開き、配置を比較しました。wxGTKでは画面本体の`root_box`を`wxNativeWindow`で組み込みました。`GtkHeaderBar`は画面本体とは別の部品です。`wxFrame`を表示する前に[GTKのウインドウに設定](https://docs.gtk.org/gtk3/method.Window.set_titlebar.html)しました。

| 比較条件 | 設定 |
| --- | --- |
| ウインドウシステム | X11（Xvfb）、Wayland（Xvfb上のWeston） |
| テーマ | Adwaita、Adwaita Dark |
| 表示倍率 | 100%、200% |
| ウインドウサイズ | 画面定義の初期値900×560、拡大時1180×730 |

4項目を組み合わせた16条件のそれぞれで、GTK3とwxGTKの位置と寸法が全12か所で一致しました。測定したのはヘッダーバー、画面本体、左右の分割領域、左パネル、接続一覧、右側の切り替え領域、設定画面の外枠とタブ、下部の操作領域と3個のボタンです。位置の原点はヘッダーバーを除く画面本体の左上です。

| 1180×730での測定例（論理ピクセル） | GTK3 | wxGTKに組み込んだ場合 |
| --- | ---: | ---: |
| ヘッダーバーの幅と高さ | 1180×46 | 1180×46 |
| 設定タブ領域の左上 | (265, 0) | (265, 0) |
| 設定タブ領域の幅と高さ | 915×676 | 915×676 |
| 下部の操作領域の幅と高さ | 1180×54 | 1180×54 |

初期値の900×560をそのまま指定すると、wxGTKでは下部のボタンが画面からはみ出しました。GTKが要求する最小サイズをwx側の表示領域にも反映すると、画面本体はX11で907×697、Waylandで943×697になりました。これらは検証環境での実測値です。実装ではテーマやフォントに応じて最小サイズを求めます。

今回測ったのは既存のGTK3部品を使った初回表示です。画像のピクセル単位の一致、操作中の変化、wxWidgetsの標準部品へ置き換えた後の配置、他のデスクトップ環境での挙動は未確認です。

### 共通の部品に置き換える見通し

wxGTK 3.2.4では、[wxNotebookの内部でGtkNotebook](https://github.com/wxWidgets/wxWidgets/blob/v3.2.4/src/gtk/notebook.cpp#L181)、[wxDataViewCtrlの内部でGtkTreeView](https://github.com/wxWidgets/wxWidgets/blob/v3.2.4/src/gtk/dataview.cpp#L4828)を生成しています。このため、タブや一覧には現在のテーマの外観を活かせる見込みがあります。余白や分割位置は個別に調整が必要です。

| 現在の画面と操作 | 共通化の候補 | 見通しと確認点 |
| --- | --- | --- |
| [ランチャー](../../../images/launcher-settings.png)の接続一覧と左右分割 | `wxDataViewCtrl`、`wxSplitterWindow` | 再現しやすい。アイコン、選択行、分割位置を比べる |
| [設定タブ](../../../images/settings-dialog.png)と入力欄 | `wxNotebook`、`wxFlexGridSizer`、標準の入力欄とボタン | 再現しやすい。[行間8、列間16、外側の余白12](../../../shared/src/settings-widget/settings-widget.cpp#L367-L374)を基に、タブが増えた場合も確認する |
| [ファイル転送](../../../images/sftp.png)の左右の一覧と下部のジョブ一覧 | `wxSplitterWindow`、`wxDataViewCtrl` | [左右と上下の分割](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L3498-L3506)を保ち、列幅とジョブ一覧の開閉を確認する |
| [端末](../../../images/local-terminal.png)の表示領域、ステータスバー、LED | boxrigの各OS用部品、状態に応じた独自描画 | 既存の描画を活かせる見込み。入力先、表示倍率、[切断時の重ね表示](../../../elder-terms-terminal/src/main-window.ui#L110-L137)を確認する |
| [コンパクトモード](../../../images/compact-mode.png)とタイトルバー | Linuxでは`GtkHeaderBar`を併用し、OSごとに実装 | 操作ボタン、LED、接続に応じた色と透明度の変化を録画して比べる |
| [端末タブ](../../../elder-terms-terminal/src/terminal-tabs.cpp#L392-L405)の分離と結合 | タブの操作とセッションの管理を分ける | ドラッグ中の表示、移動後のIMEとフォーカス、通信の継続を確認する |

## Windows向けの外部ライブラリの調査

### ビルドと動作確認の範囲

Linux上でMinGW-w64を使い、64ビットWindows用のライブラリと小さな検証プログラムをビルドしました。配布済みのライブラリには[MSYS2のUCRT64用パッケージ](https://repo.msys2.org/mingw/ucrt64/)を使いました。以下のバージョンは調査時の組み合わせです。

現行のLinux版で調べたのは共通ライブラリ、ランチャー、端末、ファイル転送、SMB1用ワーカーの5つです。`nm`で各バイナリが参照する関数名を取り出し、リンク先ごとに重複を除きました。Windows用の共有ライブラリ（DLL）が公開する名前を`objdump`で調べ、照合した結果を「一致数／参照数」で示します。

名前が一致しても、公開ヘッダーの宣言、引数の型、実行時の動作まで同じとは限りません。Windows用プログラムをLinuxで動かせるWine 9.0を使って、一部の基本操作も試しました。Windows実機での画面操作、サーバーへの接続、認証、ファイル転送は未検証です。

| 対象と用途 | 一致数／参照数 | Windows向けに確認できた範囲 |
| --- | ---: | --- |
| [wxWidgets](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-wxwidgets3.2-msw)（画面） | 対象外 | wxMSWのパッケージあり。boxrigの組み込みは未検証 |
| [libssh](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-libssh) 0.12.2（SSH、SFTP） | 81／81 | WineでSSHセッションを生成、破棄 |
| [libcurl](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-curl) 8.24.0（FTP、HTTP、WebDAV） | 28／28 | Wineで初期化し、対応プロトコルと非同期の名前解決を確認 |
| [OpenSSL](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-openssl) 4.1.1（暗号化と証明書の確認） | 48／48 | libsslは5件、libcryptoは43件。Wineでlibcurlが使う版との一致を確認 |
| [libxml2](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-libxml2) 2.15.4（WebDAVなど） | 25／25 | WineでXMLを解析 |
| [libxyzm 1.2.0](https://github.com/kekyo/libxyzm/blob/1.2.0/README_ja.md#L837-L846)（X/Y/ZMODEM） | 静的ライブラリ | 同期版と非同期版をビルド |
| libsmb2（SMB2、SMB3） | 35／35 | 同梱版からDLLを生成。Wineで通信に使う管理データを生成、破棄 |
| libdsm（SMB1） | 26／26 | 警告をエラー扱いしない調査用ビルドで、Wine上のセッション生成と破棄に成功 |
| libnfs 5.0.2（NFS） | 71／71 | DLLを生成。Wineで通信に使う管理データを生成、破棄 |
| [libnfs 6.0.2](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-libnfs) | APIに差異あり | DLLは生成できた。現行の呼び出しに必要な2関数を公開ヘッダーから参照できない |
| [GLib](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-glib2)（設定や文字列の処理） | 189／190 | WineでINI形式の設定データを読み込み |
| GIO（入出力、プロセス間通信） | 175／180 | Unix固有の5関数に差異あり |
| GObject（オブジェクト管理） | 35／35 | 関数名を照合 |
| GdkPixbuf（画像処理） | 26／26 | 関数名を照合 |
| [jemalloc](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-jemalloc) 5.4.0（メモリ管理） | 未照合 | Windows版のパッケージあり。アプリケーションへの組み込みは未検証 |

### SSHとファイル転送の入出力

移植時の課題は、ライブラリが使うソケットの待ち方です。[SSHの通信処理](../../../shared/src/connection-runtime/ssh/ssh-channel-connection.cpp#L88-L151)ではソケットを`int`で受け取り、Linuxの`epoll`と`eventfd`で通信や処理要求を待っています。[SMB2](../../../elder-terms-file-transfer/src/smb/smb-client.cpp#L103-L118)と[NFS](../../../elder-terms-file-transfer/src/nfs/nfs-rpc.cpp#L153-L162)もファイル記述子を`cardio::from_fd`に渡します。

Windowsの[ソケットを表す`SOCKET`](https://learn.microsoft.com/en-us/windows/win32/winsock/socket-data-type-2)とイベントやファイルを表す`HANDLE`は別の型です。cardioと組み合わせて、読み書きが可能になったときの通知、キャンセル、時間切れを扱います。SSH経由の転送では、端末と転送画面のどちらを先に閉じても、使用中の通信路を破棄しないことを確かめます。

### FTP、HTTP、WebDAVと証明書の確認

[FTP](../../../elder-terms-file-transfer/src/ftp/curl-ftp-session.cpp#L665-L698)と[HTTP](../../../elder-terms-file-transfer/src/http/curl-http-session.cpp#L356-L360)ではlibcurl 7.88.1以降と非同期の名前解決が必要です。アクティブモードのFTPSでは8.0.0以降を要求します。Wine上のlibcurl 8.24.0では非同期の名前解決とFTP、FTPS、HTTP、HTTPSが有効でした。

elder-termsの[証明書確認処理](../../../elder-terms-file-transfer/src/tls/certificate-policy.cpp#L242-L249)は、直接リンクしたOpenSSLとlibcurlが使うOpenSSLのバージョンが一致するかを調べます。Wineではどちらも4.1.1でした。[証明書の確認に使うコールバック](https://curl.se/libcurl/c/CURLOPT_SSL_CTX_FUNCTION.html)の対応範囲も踏まえ、Windows版にはOpenSSLを使うlibcurlと対応するDLLを一緒に配布する案を採ります。Schannelを使う版では現行のバージョン確認を通りません。

### SMB2、SMB3とSMB1

同梱のlibsmb2（`727feaaa`）は[現行のビルド設定](../../../scripts/prepare-libsmb2.mts#L37-L45)を基に、MinGW向けのコンパイル定義を調整するとDLLを生成できました。`_WINDOWS`を定義し、`asprintf`と`vasprintf`の重複定義を避けました。調査時にはコンパイラが認識しない`#pragma`の警告を抑えたため、正式なビルドでは対象の指示と影響の確認が必要です。ライブラリのソースは変更していません。[共有の列挙はlibsmb2単体で提供される機能](https://github.com/sahlberg/libsmb2/blob/727feaaa6d0f4fed1bae57745fbc2c5db9a30e64/README#L42-L52)で、DLLにも`smb2_share_enum_async`が含まれていました。

SMB1では同梱のlibdsm（`0f3edc6d`）に[既存の修正パッチ](../../../patches/libdsm-correctness.patch)を適用したビルド用のコピーを使いました。[現行の設定](../../../scripts/prepare-libdsm.mts#L54-L61)では、[getsockoptの第4引数の型](https://github.com/videolabs/libdsm/blob/0f3edc6df6ab5950f2550d453035351440f71e31/src/netbios_session.c#L126-L127)、[recvfromのバッファの符号とsocklen_tの比較](https://github.com/videolabs/libdsm/blob/0f3edc6df6ab5950f2550d453035351440f71e31/src/netbios_ns.c#L510-L514)に対する警告でビルドが止まります。

調査で得たDLLは初期化の確認にだけ使いました。移植時には3件の警告を解消できる構成を選び、既存パッチの修正内容を維持します。[専用ワーカー](../../../elder-terms-file-transfer/src/smb/smb1-worker.cpp#L270-L271)の起動と標準入出力もWindowsに合わせます。

### NFSとlibnfsのバージョン差

現在の[ビルド条件](../../../meson.build#L216)はlibnfs 5.0.2以上です。MinGWのリソースコンパイラに渡すオプションを調整し、5.0.2と6.0.2でWindows用DLLを生成しました。6.0.2ではWindowsとPOSIXのスレッド型が重複しないよう、ビルド時に`HAVE_PTHREAD`を無効にしました。

MSYS2版6.0.2の公開ヘッダーを使ってコンパイルすると、次の2関数を参照できませんでした。ライブラリの版による差なので、Linuxで6系を使うときにも確認が必要です。

| 現行の呼び出し | 6.0.2での問題と確認事項 |
| --- | --- |
| [アップロード用ファイルの作成](../../../elder-terms-file-transfer/src/nfs/nfs-client.cpp#L268-L282) | [5.0.2の`nfs_create_async`](https://github.com/sahlberg/libnfs/blob/libnfs-5.0.2/include/nfsc/libnfs.h#L1094-L1122)を参照できない。[6.0.2の`nfs_open2_async`](https://github.com/sahlberg/libnfs/blob/libnfs-6.0.2/include/nfsc/libnfs.h#L625-L660)が代替候補。既存ファイルを上書きせず、シンボリックリンクをたどらずに作成できるかを確かめる |
| [通信要求のタイムアウト設定](../../../elder-terms-file-transfer/src/nfs/nfs-rpc.cpp#L75-L86) | `LIBNFS_API_V2`のときに使う`rpc_set_timeout`は[公開ヘッダー](https://github.com/sahlberg/libnfs/blob/libnfs-6.0.2/include/nfsc/libnfs-raw.h)に宣言がなく、[内部用ヘッダー](https://github.com/sahlberg/libnfs/blob/libnfs-6.0.2/include/libnfs-private.h#L658)にある。公開APIとcardioで時間切れとキャンセルを扱う方法を確認する |

Windowsへの初期移植では5.0.2に固定する案を採ります。6系への移行は上記の動作を公開APIだけで再現できるかを確認してから判断します。[既存のAPI世代の切り替え](../../../elder-terms-file-transfer/src/nfs/nfs-api.h#L10-L22)と、サーバーとの通信に使うNFSのバージョンは別のものです。

### GLibとGIOで差し替える処理

設定の読み書きや文字列処理には引き続きGLibを使う方針です。GLibとGIOでWindows版DLLに見つからなかった6関数は、いずれもUnixのファイル記述子を扱います。

| 機能 | Windowsで差し替える関数 | 現在の利用箇所 |
| --- | --- | --- |
| [ファイル記述子の監視](https://docs.gtk.org/glib-unix/func.fd_add.html) | `g_unix_fd_add` | [シリアル機器の検出](../../../shared/src/serial-device-event-monitor.cpp#L193)、[タイトルバーのドラッグ](../../../elder-terms-terminal/src/titlebar-dock.cpp#L281) |
| [Unixの入出力ストリーム](https://docs.gtk.org/gio-unix/class.InputStream.html) | `g_unix_input_stream_new`、`g_unix_output_stream_new` | [SMB1ワーカーとの通信](../../../elder-terms-file-transfer/src/smb/smb1-worker.cpp#L270-L271) |
| [D-Busを介したファイル記述子の受け渡し](https://docs.gtk.org/gio/method.DBusConnection.call_with_unix_fd_list.html) | `g_dbus_connection_call_with_unix_fd_list`、`g_dbus_connection_call_with_unix_fd_list_finish`、`g_dbus_method_invocation_return_value_with_unix_fd_list` | [端末タブの移動](../../../elder-terms-terminal/src/terminal-dock-bus.cpp#L51-L86)、[ファイルの場所を開く操作](../../../elder-terms-file-transfer/src/file-transfer/local-file-reveal.cpp#L157-L164) |

### X/Y/ZMODEMとメモリ管理

現行の[サブモジュール](../../../.gitmodules)とビルド定義にtra-fficへの直接依存は見当たりません。X/Y/ZMODEMにはlibxyzmを使っています。単体のWin32向けビルドで`libxyzm.a`と`libxyzm_async.a`を生成できました。組み込み時には[cardioの設定](../../../elder-terms-terminal/libxyzm-cardio.mk#L11-L16)からLinux専用のio_uringを分け、端末本体と非同期版で同じcardioの設定を使います。

[Linux版に同梱しているのはlibjemalloc.so.2](../../../meson.build#L42-L55)です。Windowsでメモリの確保と解放をどのライブラリが担当するかを確かめ、同じ端末出力でメモリ使用量と処理時間を比べてjemallocの採否を決めます。

## 共通化する処理とOSごとに実装する処理

C++で共有するのは、設定の読み書き、接続の状態管理、マクロ、ログの内容、ファイル転送の手順です。画面は利用者の操作を受け取り、処理の進捗や結果を表示します。端末の描画と入力、OSの入出力とデスクトップ連携はそれぞれ独立して差し替えられるようにします。

共通コードに必要なのは「端末の表示先を変更する」「読み書きできるまで待つ」といった操作です。`GtkWidget*`、`HWND`、`SOCKET`、Unixのファイル記述子は各OSの実装内で管理します。将来macOS版を追加するときにも同じ操作を実装できるよう、LinuxとWindowsで実際に差がある箇所から分けます。

| 分ける場所 | 現在の実装と再利用する範囲 |
| --- | --- |
| 端末の状態と表示 | [TerminalRuntime](../../../elder-terms-terminal/src/terminal-runtime.cpp#L33-L75)は端末本体、UIモデル、通信とGTKのウインドウやスクロール部品をまとめて保持しています。端末本体と通信を維持したまま表示先を交換できるようにします。 |
| 設定とキー入力 | [SettingsStore](../../../shared/include/elder-terms/settings/settings-store.h#L133)の設定値と継承規則を共有します。[KeyBinding](../../../shared/include/elder-terms/key-binding.h#L20)が保持するGDKのキー値と修飾キーは、画面側で共通の表現に変換します。 |
| 通信路 | [TerminalTransport](../../../elder-terms-terminal/src/terminal-transport.h#L32)の読み書き、行列数の変更、切断の操作を活かします。シリアルポートを渡すときのファイル記述子など、OSで型が異なる部分を分けます。 |
| ファイル転送 | [RemoteFileClient](../../../elder-terms-file-transfer/src/file-transfer/remote-file-client.h#L208)の共通操作と転送の判断を活かします。[転送処理](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-engine.cpp#L8-L46)が参照するローカルファイルの属性や権限はOS別に扱います。 |
| デスクトップ連携 | ホットキーとトレイの既存の切り替えを活かし、各OSで利用できる機能を画面に伝えます。 |

現在のビルドで[共通ライブラリ](../../../shared/meson.build#L1-L13)に必要なのはGTK3、X11、Wayland、libudevなどです。[cardioのビルド設定](../../../meson.build#L214-L224)ではliburingに依存し、Linuxの非同期入出力機能であるio_uringを有効にしています。共通処理だけをビルドできるように、依存ライブラリと配布するファイルを対象OSごとに選びます。

次の表はOS別に検討する実装候補です。既存の処理と同じ通知、キャンセル、終了時の動作を実現できるかは、機能ごとに試します。

| 機能 | 現行Linux版 | Windowsの候補 | 将来のmacOSの候補 |
| --- | --- | --- | --- |
| [端末の表示と入力](../../../elder-terms-terminal/src/terminal-runtime.cpp#L1193) | boxrig GTK3 | boxrig Win32 | AppKitの表示部品 |
| [タイトルバー](../../../shared/src/connection-runtime/compact-header.cpp)とキー入力 | GtkHeaderBar、GDK | Win32のウインドウとキー入力 | AppKitのウインドウとキー入力 |
| [TCP接続](../../../shared/src/connection-runtime/tcp-connector.cpp#L104-L142)と[ログ書き込み](../../../elder-terms-terminal/src/terminal-log.cpp#L74-L145) | io_uring | OVERLAPPED I/O、I/O完了ポート | ソケットの準備通知にkqueue。ファイル書き込みは別途検証 |
| [ローカルシェルと子プロセスの終了監視](../../../elder-terms-terminal/src/terminal-connection.cpp#L884) | POSIX PTY、pidfd | ConPTY、プロセスハンドル | POSIX PTY、kqueue |
| [SSHの通信と処理要求の通知](../../../shared/src/connection-runtime/ssh/ssh-channel-connection.cpp#L119-L151) | epoll、eventfd | Win32イベント | kqueue |
| [シリアル通信](../../../elder-terms-terminal/src/terminal-serial-transport.cpp)と[機器の検出](../../../shared/src/serial-device-event-monitor.cpp) | termios、libudev | COMポート、SetupAPI | termios、IOKit |
| [転送先のローカルファイル](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-engine.cpp#L8-L46) | POSIXのパス、属性、権限 | ドライブや共有フォルダーのパス、Win32の属性とアクセス権 | POSIXのパス、属性、権限 |
| [ランチャーの制御](../../../elder-terms/src/control-socket.cpp)と[端末間の通信](../../../elder-terms-terminal/src/terminal-dock-bus.cpp#L51) | Unixドメインソケット、D-Bus | 名前付きパイプ | Unixドメインソケット、XPC |
| [デスクトップ全体のホットキー](../../../elder-terms/src/hotkey-backend.cpp) | X11、XDG Portal | RegisterHotKey | macOSで登録できるキーと制約を調べる |
| [ベル音](../../../elder-terms-terminal/src/terminal-bell-player.cpp) | libcanberra | Windowsのサウンド機能 | AppKitのサウンド機能 |
| [実行ファイルの場所](../../../elder-terms/src/main-window.cpp#L17)と[SMB1ワーカーの起動](../../../elder-terms-file-transfer/src/smb/smb1-client.cpp#L349) | `/proc/self/exe` | Win32 API | DarwinのAPI |

macOS版に着手したら、まずboxrig coreをビルドして、疑似端末から受け取ったシェルの出力を解釈できることを確かめます。その次の検討対象はAppKitでの文字描画、IME変換中の表示、入力先の切り替えです。

## 動作中のタブを別ウインドウへ移す方法

端末を別ウインドウに移した後も、同じシェルやSSH接続で入力を続けられることが目標です。現在は端末の画面や履歴、未送信データなどを保存したチェックポイントと、通信路を指すファイル記述子を別プロセスへ渡します。ローカルシェルのPTYを直接読み書きするのは移動先のプロセスです。SSHでは認証済みの接続を元のプロセスに残し、移動後の通信を中継します。[現在の引き渡しデータ](../../../elder-terms-terminal/src/terminal-dock-bus.h#L9-L45)・[plan30の移動前後の測定](./plan30-terminal-tab-docking.md#L143-L156)

| 方式 | 移動時の処理 | 利点と負担 |
| --- | --- | --- |
| 現行の複数プロセス | 移動先で端末を復元し、通信路を引き渡すか中継する | プロセス障害の影響を分けられる。通信路ごとに引き渡し方法が必要になる |
| 1プロセスで複数ウインドウ | 同じセッションを維持し、表示先を変更する | 通信路を渡す必要がなくなる。プロセスが終了すると全ウインドウに影響する |
| セッション管理専用のプロセス | 通信の所有者を固定し、表示先との接続を切り替える | 画面の寿命と通信を分けられる。通常の入出力にもIPCが加わる |

移植しやすさを優先し、まず同一プロセス内の移動を試します。参考にするのはboxrigの[同じConPTYセッションを2つのウインドウ間で移す例](https://github.com/kekyo/boxrig/blob/1.1.0/examples/win32/transfer.c)です。[Win32の移設条件](https://github.com/kekyo/boxrig/blob/1.1.0/docs/ja/platforms/win32.md#L82-L102)に従い、移動元と移動先のウインドウを同じプロセスの同じUIスレッドで作ります。親子のウインドウで表示倍率の扱いもそろえます。Windowsで別プロセスへ通信路を引き渡す方法は未検証です。

## 移植の順序と各段階の完了条件

各段階の成果物は、その時点で移植した機能を操作できるアプリケーションです。調査用プログラムで得た結果は、各段階のビルドと試験で比較に使います。

### 33.1 Linuxで既存のランチャーと設定画面をwxGTKに組み込む

比較の基準は現行のLinux版です。X11とWaylandで同じ接続設定を使い、ローカル端末、SSH、SFTPを操作します。ホットキーとトレイはデスクトップ環境ごとに利用できた方式を記録します。

測定の基にするのは[入力遅延の調査](./plan11-terminal-input-latency.md)と[タブ移動の性能試験](../../../elder-terms-terminal/tests/terminal-docking-performance.mts)です。キー入力から表示までの時間と、シェルから端末への問い合わせが往復する時間を別々に測ります。

最初の成果物は既存の設定画面を組み込んだwxGTKのランチャーです。GTKが要求する最小サイズを反映し、画面を閉じるときに各部品を一度だけ破棄します。端末の起動には既存のLinux版を使います。

完了条件は、接続先を選び、設定を編集して保存し、再起動後に同じ設定で端末を開けることです。前述の16条件で12か所の配置を比較し、ボタンが隠れず、キーボードでも操作できることを確認します。再現に必要な設定、入力データ、機器、表示倍率、測定方法と結果を残します。

### 33.2 LinuxとWindowsで同じ画面からローカル端末を開く

最初に作るのはローカルシェルの出力を受信しながら表示先を交換できる小さな端末です。GTK3版で端末の状態と表示先を分け、交換後も同じシェルで履歴を参照できるかを確かめます。設定の読み書き、キーの変換、交換に失敗したときの復帰も試します。

組み込む部品は、LinuxのwxGTKではboxrig GTK3、WindowsのwxMSWではboxrig Win32です。Linuxの疑似端末とWindowsのConPTYでそれぞれシェルを起動し、wxWidgetsのイベント処理とcardioの入出力を連携させます。

完了条件は、両OSでシェルを開閉でき、日本語の変換と確定、コピーと貼り付け、行列数の変更、フォーカスの復帰が動くことです。表示倍率の異なる画面に移したときの描画と受信中の入力遅延を確認します。組み込みに問題があれば再現手順と原因を記録し、共通画面の実装に進む前に方式を再検討します。

### 33.3 ランチャーと設定画面を共通化する

共通化の対象はまず左の接続一覧と左右の分割です。設定タブは接続先の種類ごとにwxWidgetsの標準部品へ移し、Linuxでは移行中も残りのGTK3部品を使える状態に保ちます。設定値の継承と保存には既存の`SettingsStore`を使います。

完了条件は、両OSで接続先の作成、編集、入力内容の検証、保存、再読み込みができ、指定した設定でローカル端末が開くことです。Linuxでは33.1の配置と見比べ、狭い画面でも必要なタブと操作ボタンに到達できることを確認します。

### 33.4 SSH、Telnet、シリアル通信を移植する

追加する順序はSSH、Telnet、シリアル通信です。`TerminalTransport`の読み書きと切断の操作を共通化し、1方式ずつ接続から切断までを端末画面で試します。SSHでは認証と中継、シリアル通信では機器の検出と取り外しも扱います。

完了条件は、各通信方式で送受信、キャンセル、切断、再接続を確認できることです。接続先が応答しない場合も画面を操作でき、切断時の案内から再接続して入力を続けられることを確かめます。

### 33.5 SFTP、FTP、HTTP、WebDAVの転送画面を共通化する

共通化するのはローカルとリモートの一覧、転送ジョブ、進捗表示です。まず認証済みのSSH接続からSFTPを開きます。次にFTPとFTPS、HTTPとHTTPS、WebDAVを順に追加し、各段階で実際にファイルを転送します。

完了条件は、各方式が対応する操作で転送したファイルの内容が一致し、進捗、キャンセル、失敗時の表示が正しいことです。FTPSとHTTPSでは証明書の確認、承認、拒否を試します。Windowsでは日本語を含むファイル名、ドライブと共有フォルダーのパス、書き込み権限がない場合も確認します。

### 33.6 SMB、NFS、X/Y/ZMODEMを順に追加する

| 順序 | 操作できるようにする機能 | 完了条件 |
| --- | --- | --- |
| 1 | libsmb2によるSMB2、SMB3の転送 | 共有を列挙し、選んだ共有で一覧取得、送受信、キャンセルができる |
| 2 | libdsmと専用ワーカーによるSMB1の転送 | 警告を解消した構成でビルドでき、ワーカー経由で転送できる。異常終了後も再接続できる |
| 3 | libnfs 5.0.2によるNFSの転送 | 送受信、時間切れ、キャンセルを確認できる。新規作成時に同名の既存ファイルやリンク先を変更しない |
| 4 | libxyzmによる端末上のX/Y/ZMODEM転送 | 各方式で転送内容が一致し、完了後と中断後に端末の入力へ戻れる |

### 33.7 タブ移動とデスクトップ連携を仕上げる

試験対象はローカル端末とSSH端末です。それぞれ別ウインドウに移して戻し、移動の前後で同じセッションを操作します。[SSHとSFTPの既存試験](../../../elder-terms-terminal/tests/terminal-docking-ssh.mts)に合わせ、移動前に開いたSFTP画面で移動後にも転送を続けられるかを確かめます。

比較項目は、移動中の入力停止時間、受信の欠落や重複、失敗時の復帰、ウインドウを閉じたときの影響です。現行方式と同一プロセス方式で比べ、専用プロセスが必要な場合は中継による遅延も測ります。通信を維持できる条件と障害の影響範囲を基にプロセス構成を決めます。

デスクトップ連携の対象は、コンパクトモード、タイトルバー、トレイ、ホットキー、ベル音です。環境ごとに利用できる機能と制約を記録します。

完了条件は、タブを往復させても通信と転送が続き、移動に失敗しても元の端末で入力を続けられることです。各環境で利用できる機能と画面から選べる操作が一致することも確認します。

## 計画全体の完了条件

LinuxとWindowsで33.1から33.7までの該当する操作を確認し、段階ごとの完了条件と照合します。記録に残すのは、OS別に画面の構成、端末の描画と入力、通信の所有者、共通化できた範囲を示す比較表です。採否の理由、未検証の組み合わせ、将来macOSで実装する箇所も記載します。

実装前に用意するのは、利用者から見える動作を再現する試験です。変更前の失敗と変更後の成功を確認して段階ごとにコミットします。タブ移動や入力中の表示は録画でも照合します。

Linux版の完了条件は、警告なくビルドでき、`make test`で全体試験が通ることです。Windows版はMinGW-w64でビルドし、Wineで繰り返せる試験とWindows実機で行う試験を分けます。Wineとの互換性のために試せない場合は、実機を遠隔操作する`agent-rover`を使います。実機での確認対象は、配布するDLLの組み合わせでの起動、IME、表示倍率、通信、転送、機器の検出です。
