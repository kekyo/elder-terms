# plan33 LinuxとWindowsへの移植記録

2026年12月25日更新。[移植計画](./plan33-multiplatform.md)の33.1から33.7までを実装し、下表の範囲で試験した。Linuxの通常ビルドは引き続きGTK3版を作る。wxWidgetsを使う場合はビルド時に有効にする。Windowsでは試作版のランチャーと端末を1つの実行ファイルにまとめた。

## 実装した範囲と残る確認

| 段階 | 確認できたこと | 残る作業 |
| --- | --- | --- |
| 33.1 既存画面の組み込み | wxGTK上で既存の設定画面を操作し、保存、再起動、端末起動を確認した。16条件で12か所の配置がGTK3版と一致した | 実際のGNOME、KDE Plasmaなどでデスクトップ連携を比較する |
| 33.2 ローカル端末 | 両OSでシェルの状態を保ったままウインドウを移し、入力、コピー、貼り付け、行列数の変更、受信中のキー応答、終了を確認した。Linuxでは日本語変換、異なる表示倍率、移動失敗時の復帰も確認した | Windowsで日本語を変換し、表示倍率が異なる画面間でウインドウを移す |
| 33.3 共通ランチャー | 接続一覧と設定欄を左右に分けた。ローカル、SSH、Telnet、シリアルと転送用の接続設定を編集できる。両OSで作成、保存、再読み込みを確認し、設定を継承した接続先を開けた | 共通画面で文字列を入力している項目を既存の選択欄などにそろえる。テーマの作成と管理を移す |
| 33.4 通信 | SSH、Telnet、シリアルで送受信と再接続を確認した。Windows向けにSSH認証と中継、COMポートの検出と手入力を試した | 実機でUSB機器の抜き差しを確認する。Windowsでの機器の識別方法やモデム信号による自動復帰、追加のSSH認証方式も検討する |
| 33.5 転送画面 | LinuxとWineでSFTP、FTP、FTPS、HTTP、HTTPS、WebDAVを試した。書き込みを拒否されたときの失敗表示も確認した。Windows 11実機ではSFTPとHTTPの受信内容が一致した | Wineで確認した共有フォルダーの一覧と権限不足時の操作を、Windows実機のネットワーク共有でも試す |
| 33.6 その他の転送 | LinuxとWineでSMB1、2、3とNFS 2、3、4.0の送受信とキャンセルを確認した。SMB1のワーカー終了後に再接続できた。X/Y/ZMODEMで送受信後と中断後に端末入力を再開できた | 実機のシリアル回線でも転送する |
| 33.7 タブとデスクトップ | 同じシェルでのタブ往復、SFTPの継続、移動を拒否されたときの復帰、コンパクト表示、ベル通知を確認した。X11とWindowsでホットキーとトレイを試した | GNOME、KDE Plasmaなどでトレイとホットキーの動作を比較する。スピーカーからのベル音を確認する |

## 試作版の操作

Linuxで既存のランチャーを使うには、wxGTKを有効にしてビルドした `.build/elder-terms/elder-terms` を起動する。GTK3の部品を[wxNativeWindow](https://github.com/wxWidgets/wxWidgets/blob/v3.2.4/interface/wx/nativewin.h)で組み込んだ。設定画面と、そこから起動するLinux版の端末と転送画面は従来の機能を使える。

共通ランチャーを使うには、Linuxでは `.build/elder-terms-terminal/wx-terminal`、Windowsでは `elder-terms-terminal-win32.exe` に次の引数を指定する。

| 引数 | 起動時の動作 |
| --- | --- |
| なし | Linuxでは利用者のシェル、Windowsでは `cmd.exe` を開く |
| `--launcher` | 通常の設定ディレクトリーを使って共通ランチャーを開く |
| `--launcher CONFIG_DIR` | 指定したディレクトリーの `global.ini` を既定値とし、`connections` 内のINIファイルを一覧表示する |
| `-c CONNECTION.ini` | 対応する接続先を直接開く |

初めて試す場合は、空のディレクトリーを `CONFIG_DIR` に指定する。Ctrl+Nで新規作成し、Ctrl+1で名前を入力する。Ctrl+4で接続の種類を選ぶ。Ctrl+2とCtrl+3で先頭の2項目に移動できる。例えばローカルならコマンドと端末種別、SSHなら接続先とポート番号である。Inheritで継承値に戻す。Ctrl+Sで保存し、Ctrl+Rで読み直す。F5で接続する。

接続中もランチャーを表示したまま、別の接続を開ける。端末を閉じてもランチャーは前面に出ない。ランチャーを終了しても、開いている端末は引き続き使える。

共通ランチャーでは設定名の右に入力欄を置いた。Generalで既存のテーマを選べる。接続別の設定、テーマ、全体設定の順で、最初に値を指定したものを使う。全体設定はConnectionsメニューのApplication settingsで変更できる。

Ctrl+5でMacros、Ctrl+6でLinksを開ける。規則を追加、編集、削除できる。Move upとMove downで適用順を変えられる。タブが見切れる場合はConnectionsメニューからも開ける。Linuxの共通端末ではマクロの自動応答、リンクからのコマンド実行、ログの記録まで確認した。Windowsの共通端末での実行には未対応の機能が残る。

Linuxではタイトルバーのメニューボタンからタブ操作や拡大、縮小を選べる。紙飛行機のボタンで利用できる転送方法を選ぶ。端末を右クリックすると、コピーや貼り付けのメニューが開く。

| キー | 動作 |
| --- | --- |
| Ctrl+Shift+T | 表示中の接続設定で別のセッションを開き、新しいタブに表示する |
| Ctrl+Tab | 次のタブを選ぶ。タブの見出しをクリックしても切り替えられる |
| F6 | タブを新しいウインドウに移す。元のウインドウに別のタブが残っていれば、もう一度押すと元の位置に戻る |
| Ctrl+ホイール | 文字を拡大、縮小する |
| F7 | コンパクト表示と通常表示を切り替える |
| Ctrl+Shift+C、Ctrl+Shift+V | 選択内容をコピーする。クリップボードから貼り付ける |
| Ctrl+Shift+F | 接続したSSHの認証情報を使ってSFTPを開く |
| Ctrl+Shift+M | バイナリー転送に対応する端末でX/Y/ZMODEMを開く |
| Ctrl+Shift+R | 切断した接続先の設定を読み直して再接続する |
| Ctrl+Shift+W | 選択中のタブを閉じる。ウインドウの閉じるボタンは、そのウインドウ内の全タブを閉じる |

## 共通の転送画面

SSH端末でCtrl+Shift+Fを押すと、認証済みの接続でSFTPを開く。単独で接続する場合は、ランチャーでFTP、FTPS、HTTP、HTTPS、WebDAV、SMB、NFSの接続先を選ぶ。単独の転送画面は直接接続に対応する。SSH中継が指定されている場合は、直接接続に切り替えずにエラーを表示する。

| 操作 | キー |
| --- | --- |
| ローカルとリモートの一覧にフォーカスを移す | Ctrl+1、Ctrl+2 |
| リモートの場所を入力する | Ctrl+L、入力後にEnter |
| 選択したファイルを送る、受け取る | Ctrl+U、Ctrl+D |
| キャンセルする | Ctrl+K |
| 一覧を更新する。切断後は再接続する | F5 |
| 転送画面を閉じる | Ctrl+W |

ディレクトリーはダブルクリックで開く。対象は1回につき1ファイルである。HTTPとHTTPSはリンク先のダウンロードに対応する。進捗は転送先のファイル名が確定するまで最大99%とする。転送完了後に一覧の更新だけが失敗した場合は、転送自体の失敗と区別して表示する。

### 通信方式による違い

- SFTPでは、Linuxは[libsshのSFTP API](https://api.libssh.org/stable/group__libssh__sftp.html)を使う。Windowsでは[libsshのチャネル](https://api.libssh.org/stable/group__libssh__channel.html)で[SFTPバージョン3](https://datatracker.ietf.org/doc/html/draft-ietf-secsh-filexfer-02)の要求と応答を扱う。ファイルを排他的に作成し、端末の読み書きを並行して進める。キャンセル後は同じSSH接続で転送用チャネルを開き直す。
- FTPとFTPSでは、一時ディレクトリーを作ってからその中に送信する。最後に同名のファイルがないことを再確認して名前を変更する。[FTPの名前変更](https://www.rfc-editor.org/rfc/rfc959.html#section-4.1.3)では、確認と変更の間に別の利用者が同名ファイルを作る場合まで上書きを防ぐ保証はない。
- WebDAVでは一時ファイルを作るときに `If-None-Match: *`、[MOVEで名前を変更する](https://www.rfc-editor.org/rfc/rfc4918.html#section-9.9)ときに `Overwrite: F` を指定する。衝突した相手のファイルは削除しない。通信が切れて処理結果を確認できない場合は、一時ファイルが残ることがある。
- FTPSとHTTPSでは証明書を検証する。Windowsでは[OSの証明書ストア](https://curl.se/libcurl/c/CURLOPT_SSL_OPTIONS.html)や指定した認証局の証明書を使う。[接続先の名前やIPアドレス](https://docs.openssl.org/4.1/man3/X509_VERIFY_PARAM_set1_host/)も照合する。確認画面での承認はその接続だけに適用する。
- SMBではバージョン2と3の共有一覧と送受信にlibsmb2を使う。[MinGWでの型宣言](https://github.com/sahlberg/libsmb2/blob/727feaaa6d0f4fed1bae57745fbc2c5db9a30e64/lib/compat.h#L287)に合わせ、Windowsのソケット型とMinGWの文字列整形関数を使う。SDKのビルド時だけMSVC用のpragmaを除外する。

### 確認した動作

LinuxとWineでは、日本語名の168,035バイトのファイルを送受信し、元データと比較した。HTTPとHTTPSでは受信内容を比較した。応答の停止中にキャンセルした場合、書き込み先が読み取り専用の場合、WebDAVの一時ファイル名が重なった場合も試した。SFTPは端末の表示先を交換し、キャンセル後も同じシェルとSSH接続で転送できた。

WindowsでWebDAVへの送信が65,536バイトで停止した。[WSAEventSelectの書き込み通知](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-wsaeventselect)を登録した直後にもソケットの状態を確かめ、書き込める場合は次の通知を待たずに続行するようにした。

Windows 11実機ではFTPとHTTPの設定を編集し、ループバック上のHTTPサーバーから「転送.bin」を取得した。最初の試験では[libxml2](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-libxml2)が必要とする `zlib1.dll` が不足していた。DLLを追加し、ダウンロード後の不要なページ再取得を省いて、ファイルの内容と要求回数を確認した。

### SMB1のワーカー

SMB1はバージョンを明示したときに専用のプロセスで扱う。Linuxは従来のワーカーを共用する。Windowsでは同じディレクトリーの `elder-terms-smb1-worker.exe` を起動し、[子プロセスが継承できるハンドル](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-updateprocthreadattribute)を制限する。認証情報は親プロセス内で接続を済ませた[名前付きパイプ](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-createnamedpipew)だけで送る。受信フレームの長さと要求番号を確認する。

既存の修正を維持し、[MinGW用の追加パッチ](../../../patches/libdsm-mingw.patch)をビルド先だけに適用した。[getsockopt](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-getsockopt)と[recvfrom](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-recvfrom)の引数と長さの型を合わせ、警告をエラーとしてビルドした。実際の接続では[接続の完了待ち](https://learn.microsoft.com/en-us/windows/win32/api/winsock2/nf-winsock2-connect)を示す `WSAEWOULDBLOCK` も扱う必要があった。

[SMBの画面試験](../../../elder-terms-terminal/tests/wx-terminal-smb.sh)では、試験専用のネットワーク内でSambaを起動した。LinuxとWineで共有を列挙し、日本語名のファイルを往復させた。SMB1ではワーカーを強制終了し、一覧更新時に失敗を確認した。F5を押して再認証すると一覧を再び開けた。応答のない状態でもキャンセルできた。

### NFSのバージョンとファイル作成

[libnfs 5.0.2](https://github.com/sahlberg/libnfs/releases/tag/libnfs-5.0.2)をWindows用にビルドした。MinGWが定義しないリンク非追跡のフラグには、同版の[Windows向けの定義値](https://github.com/sahlberg/libnfs/blob/libnfs-5.0.2/include/win32/win32_compat.h)を使った。NFS 2と3ではエクスポート、4.0ではサーバーの公開する名前空間内のパスを指定する。接続先で使用するユーザーID、グループID、追加グループの一覧を設定できる。

SDKの作成時は C の警告設定をリソースコンパイラーに渡さず、ファイル情報の型を先に宣言した。自動生成コードの未使用変数と、[終端を含む長さを確保してコピーする箇所](https://github.com/sahlberg/libnfs/blob/libnfs-5.0.2/win32/win32_compat.c#L53-L61)の切り詰め警告は、原因を確認した上でこのSDKだけ警告対象から外した。

[仮想マシンを使う画面試験](../../../elder-terms-terminal/tests/wx-terminal-nfs.sh)では、NFS 2、3、4.0を1つずつ有効にした。LinuxとWineのそれぞれで送受信した内容が一致した。同名の既存ファイル、シンボリックリンクとそのリンク先を変更せずに送信を拒否した。サーバーへの書き込み要求を保留し、キャンセルと4秒の時間切れを別々に確認した。

### 端末からのX/Y/ZMODEM転送

Linuxではローカル端末と通信端末、WindowsではSSH、Telnet、シリアル端末から開ける。Windowsのローカル端末には、転送に必要なバイト列をそのまま送受信する経路を設けていない。メニューでは選択できない。

送信するときはファイル1つの絶対パスを指定する。受信するときは保存先ディレクトリーの絶対パスを指定する。受信ファイル名はXMODEMでは `received.bin`、YMODEMとZMODEMでは送信側から受け取った名前を使う。既存ファイルへの上書きは行わない。XMODEMでは末尾に[ブロックを埋めるバイト](https://github.com/kekyo/libxyzm/blob/fb54a8200222125e8ec85a7b7104d79e68b66a74/README_ja.md#L781)が含まれる場合がある。

[双方向の転送試験](../../../elder-terms-terminal/tests/wx-terminal-modem.sh)では、socatでつないだ2つの仮想シリアルポートの一方を端末で開き、もう一方でlrzszを実行した。Windows側にはWineのCOM77を割り当てた。各方式で16,384バイトを送信、受信し、元の内容と照合した。転送後とキャンセル後に同じ端末から文字を送信できた。XMODEMで同名ファイルがある場合は失敗表示となり、内容は変わらなかった。

## タブ移動とデスクトップ連携

端末はタブごとに1つの接続を保つ。同じアプリケーション内では、タブをウインドウ間で移しても、シェルや通信相手への接続を作り直す必要がない。SFTPも同じSSH接続を使い続ける。この構成では、ウインドウをまたいでデータを受け渡す専用の中継プロセスが不要になる。中継の遅延は測っていない。アプリケーションが異常終了すれば、同じプロセス内の全タブが影響を受ける。別々に起動したアプリケーションの間でタブを移動することはできない。

- [ローカル端末の試験](../../../elder-terms-terminal/tests/wx-terminal-tabs.sh)では、2つのシェルに別々の入力を送り、プロセスIDと受信文字列を照合した。移動、復帰、再移動、移動先の終了を経ても、もう一方のシェルで入力できた。Windows 11では、別々の環境変数を設定して同じ操作を確認した。
- [SSHとSFTPの試験](../../../elder-terms-terminal/tests/wx-terminal-ssh.sh)では、アップロード中に試験用SFTPサーバーを一時停止し、SSHタブを移して戻した。サーバーを再開し、受信したファイルと元のファイルを比較した。LinuxとWineで内容が一致し、SSH接続とシェルのプロセスIDは移動前と同じだった。
- [WaylandでのSSHとSFTPの試験](../../../elder-terms-terminal/tests/wx-terminal-wayland-ssh-sftp.sh)では、Weston上で2つのSSHタブを開いた。最初のタブを別ウインドウに移し、元に戻した。両方のシェルがそれぞれの入力を順番どおり受け取った。移動前に送った168,035バイトのファイルを復帰後に同じSSH接続から受け取り、元のファイルと照合した。
- [移動を拒否する試験](../../../elder-terms-terminal/tests/wx-terminal-refuse.sh)では、移動先で表示できないときに元の端末へフォーカスが戻り、文字を追加入力できた。Linuxで代替の端末部品を使って拒否を再現した。

移動前後の2文字を同じシェルが受け取った時刻の差を、それぞれ3回測った。中央値はローカル端末で既存のGTK3版が112.8ms、wx版が94.8ms、SSHで既存版が139.3ms、wx版が72.2msだった。ウインドウを探してフォーカスを移す時間も含む。[測定条件と各回の結果](./plan33-linux-baseline.md#入力が再開するまでの測り方)に、移動後の大量出力で見られたばらつきも記録した。

### 画面と通知

通常表示では下端に従来と同じ丸いランプが並ぶ。左から接続（CONN）、ログ記録（LOG）、送信（SD）、受信（RD）を表す。F7でこの表示を隠し、端末の行数を増やせる。Linuxでは[GTKのタイトルバー](https://docs.gtk.org/gtk3/method.Window.set_titlebar.html)と既存の高さ調整、受信とベルの視覚効果を使う。Windowsでは標準のタイトルバーを使う。ベルを受けると両OSで一時的にタイトルとタブに `[BEL]` を付け、[システムのベル](https://docs.wxwidgets.org/3.2/group__group__funcmacro__dialog.html)を呼び出す。Windowsでは非アクティブなウインドウのタスクバーにも通知する。

[Linuxの録画試験](../../../elder-terms-terminal/tests/wx-terminal-caption.mts)では、通常表示からコンパクト表示にするとタイトルバーが低くなり、戻すと元の高さになることと、背景色の変化を検証した。Adwaitaで900×600のウインドウを使うと、端末は125列のまま34行、37行、34行の順に変化した。Windowsでは疑似コンソールが報告する行数の増減と復元を確認した。

### ランチャーのトレイとホットキー

`global.ini` の `[general]` にある `startup_mode` と `open_application` を使う。ホットキーの既定値は `ctrl+alt+t`。登録できた機能をDesktopメニューから切り替えられる。

| 起動方法 | 動作 |
| --- | --- |
| `window` | 接続一覧を表示する |
| `window_and_tray` | 接続一覧を表示し、利用可能ならトレイにも登録する |
| `tray` | トレイへの登録に成功したときだけ接続一覧を隠す |
| `background` | ホットキーを登録できたときだけ接続一覧を隠す |

トレイが有効なときはウインドウを閉じると隠れ、トレイから再表示できる。終了するにはCtrl+QまたはメニューのQuitを選ぶ。Windows 11実機では `tray` で起動し、Ctrl+Alt+F9で表示、Alt+F4で格納、再表示、終了を確認した。[X11の試験](../../../elder-terms-terminal/tests/wx-terminal-desktop.sh)ではトレイのない環境でも接続一覧が表示され、別のアプリケーションからホットキーで戻れた。試験時に `stalonetray` が実行できる場合はトレイから開く操作も試す。今回のX11環境では、アイコンを1回クリックすると接続一覧が表示された。右クリックで保存済みの接続先を開いたり、起動済みのウインドウを前面に出したりできる。同じメニューからアプリケーション設定、製品情報、終了も選べる。

wx版がデスクトップ全体のキーを登録するのはX11とWindowsである。Waylandではホットキーの項目を出さない。既存のGTK3版が備えるXDG PortalとStatusNotifierItemへの接続は、wx版にはまだ移していない。[トレイの利用可否](https://docs.wxwidgets.org/3.2/classwx_task_bar_icon.html)は起動先のデスクトップに応じて判定する。

## OSごとに分けた処理

| 対象 | Linux | Windows | 将来のmacOS |
| --- | --- | --- | --- |
| 画面 | 既存画面を残せるwxGTKと、新規の共通画面 | wxMSWで共通画面を表示 | wxOSXで共通画面の操作とキー割り当てを確認する |
| 描画と入力 | boxrig GTK3、GTKの入力メソッド | boxrig Win32、ウインドウごとの表示倍率と変換候補位置を更新 | ネイティブの描画先、テキスト入力、表示倍率を扱う実装を追加する |
| ローカルシェル | 疑似端末と既存の端末実行環境 | Windowsの疑似コンソールConPTYと子プロセス | 疑似端末と子プロセスの起動・終了を移植する |
| 通信の所有者 | 端末の実行環境が接続を保持 | 端末がcardioで接続を保持し、読み書きを中止してから閉じる | OSごとの待機とイベント処理を接続する |
| 通知 | GTKのタイトルバー、X11のホットキー | ネイティブのタイトルバー、トレイ、グローバルホットキー | タイトルバー、メニューバーと通知の操作をAppKitに合わせる |
| 移動 | GTKの表示先とフォーカスを更新 | 同じ子ウインドウの大きさとフォーカスを更新 | ネイティブ部品を再配置できるかを確認する |

共通画面が[端末の表示先](../../../elder-terms-terminal/src/wx/terminal-host.h)に依頼するのは、移動、フォーカス、コピー、貼り付け、停止である。接続を持つ端末を生かしたまま、表示先の親だけを変える。移動先で表示できなければ、元のウインドウに戻す。移動先が拒否する条件は[代替の表示先を使う試験](../../../elder-terms-terminal/tests/wx-terminal-refuse.sh)で再現した。

設定の継承と保存には共通のSettingsStoreを使う。[GLibのファイル名](https://docs.gtk.org/glib/file-utils.html)とWindowsのパスの表現は入出力時に変換する。コマンドは[Windowsの引数の規則](https://learn.microsoft.com/en-us/cpp/c-language/parsing-c-command-line-arguments)に合わせて空白、引用符、末尾のバックスラッシュを扱う。

## Linuxでの再現手順

既存のビルド環境に加えて、wxGTK 3.2の開発ファイルと `wx-config` を用意する。今回の環境ではUbuntuの `libwxgtk3.2-dev` などを作業用ディレクトリーに展開し、wxGTK 3.2.4を使用した。

```bash
make build
meson setup .build --reconfigure -Dwxgtk=enabled
ninja -C .build
meson test -C .build 'wx-*' --print-errorlogs
timeout 30 xvfb-run -a elder-terms-terminal/tests/wx-terminal-ime.sh \
  "$PWD/.build/elder-terms-terminal/wx-terminal"
make test
```

`make build` は試験用フォントを `.build/test-fonts` に用意する。別のビルド先でネイティブ試験を実行する場合は、同じ場所を指す `test-fonts` リンクをそのビルド先に用意する。通常のGTK3版に戻すには `meson setup .build --reconfigure -Dwxgtk=disabled` と `ninja -C .build` を実行する。

[配置試験](../../../elder-terms/tests/wx-layout.sh)の組み合わせはX11とWayland、等倍と2倍、Adwaitaの明暗、初期サイズと拡大時である。比較対象はGTK3で作った同じ12か所の部品である。共通ランチャーはwxWidgetsの標準部品を使うため、この一致結果は適用できない。こちらは560×370のウインドウでタブ、保存、接続に到達できるかを調べた。

[Wayland試験](../../../elder-terms-terminal/tests/wx-terminal-wayland.sh)ではWestonに等倍の1280×810と2倍の980×700の出力を設けた。端末を移すとWaylandの描画バッファーの倍率が1から2に変わり、その後も同じシェルで入力できた。[入力遅延の測定条件と録画結果](./plan33-linux-baseline.md)も記録した。

[日本語入力試験](../../../elder-terms-terminal/tests/wx-terminal-ime.sh)では一時的なIBusとMozcを起動する。F6の前後にそれぞれ `kanji` を変換し、今回の環境ではシェルが両方とも「感じ」を受け取った。IBusが周辺テキストを取得できない旨の警告も出た。[boxrigのGTK3入力処理](https://github.com/kekyo/boxrig/blob/1.1.0/src/gtk3/input.c#L1558)を確認した。変換と確定は成功したが、周辺テキストを必要とする再変換は未確認である。

## Windowsでの再現手順

Linux上でMinGW-w64の64ビット版を使用した。試験したコンパイラーは `x86_64-w64-mingw32-g++` の13-win32である。[wxWidgets 3.2.8.1](https://github.com/wxWidgets/wxWidgets/releases/tag/v3.2.8.1)のソースを展開し、その絶対パスを `WX_SOURCE` に指定する。アプリケーションと同じコンパイラーでwxMSWをビルドする。

```bash
export WX_PREFIX="$PWD/.build/wx-msw"
mkdir -p .build/wx-build
(
  cd .build/wx-build
  "$WX_SOURCE/configure" --host=x86_64-w64-mingw32 --with-msw --enable-unicode \
    --with-libpng=builtin --with-libjpeg=builtin --with-libtiff=builtin \
    --with-zlib=builtin --with-regex=builtin --disable-webview --disable-mediactrl \
    --disable-stc --disable-richtext --disable-xrc --disable-propgrid --disable-ribbon \
    --prefix="$WX_PREFIX" --disable-debug --enable-shared CXXFLAGS="-O2 -std=c++20"
  make -j8
  make install
)
make -C deps/boxrig install-win32-amd64 PREFIX="$PWD/deps/boxrig/build/win32-sdk"
make -C deps/cardio build/win32/shared/libcardio.dll
```

[MSYS2 UCRT64のパッケージ](https://repo.msys2.org/mingw/ucrt64/)からglib2、gettext-runtime、libiconv、pcre2、libssh、openssl、libwinpthread、zlibを同じ場所に展開する。転送にはcurl、brotli、libidn2、libpsl、libssh2、nghttp2、ngtcp2、nghttp3、libunistring、libxml2、zstd、libtasn1も使う。今回の組み合わせはGLib 2.90.3、libssh 0.12.2、OpenSSL 4.1.1、libcurl 8.24.0、libxml2 2.15.4で、取得時にリポジトリーのSHA-256と照合した。`GLIB_PREFIX` には展開した `ucrt64` の絶対パスを指定する。実行時のPCRE2、winpthreads、zlibを別の場所に置いた場合は `RUNTIME_PREFIX` も指定する。

```bash
export GLIB_PREFIX="$PWD/.build/msys2/ucrt64"
make -C shared -f Makefile.win32 check
make -C elder-terms-terminal -f Makefile.win32 smb2-sdk smb1-sdk nfs-sdk
make -C elder-terms-terminal -f Makefile.win32 stage
make -C elder-terms-terminal -f Makefile.win32 test-ssh test-sftp test-telnet test-serial test-unc
make -C elder-terms-terminal -f Makefile.win32 test-ftp test-web test-smb test-smb1 test-nfs test-modem
make -C elder-terms-terminal -f Makefile.win32 test
```

`stage` は実行ファイルと必要なDLLを `.build/win32-terminal` にそろえる。アプリケーションには `-Wall -Wextra -Werror` を指定した。今回の環境で[MSYS2のwxWidgets](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-wxwidgets3.2-msw)のDLLとGCC 13の実行時ライブラリを混ぜたときは、起動時に必要な関数を解決できなかった。上記のビルドで解消した。wxWidgets自体のビルドでは同梱のPCRE2、TIFF、Expatおよびハッシュ処理で警告が出た。外部ソースは変更していない。

`test-ssh` ではLinux用にビルドした `.build/elder-terms-terminal/ssh-channel-connection-test` も使う。FTPの試験ではLinux版の `.build/elder-terms-file-transfer/ftp-test-server` を使う。SMBの試験ではPodmanでSambaを起動する。各試験にはXvfb、xdotool、xprop、socat、OpenSSHのクライアントとサーバーが必要である。最後の `test` は[Windows実機試験](../../../elder-terms-terminal/tests/wx-terminal-win32.test.ts)であり、agent-roverの接続先 `win11` を使う。実機の一時ディレクトリーに実行ファイル、DLL、試験用設定を配置する。終了時には削除する。

今回の試用版は `artifacts/plan33/elder-terms-win64-preview.zip` にまとめた。内容は上の実機試験で使用したアプリケーション、SMB1ワーカー、32本のDLL、ランプ画像とライセンス文書である。試験用のサーバーや鍵は含まない。展開したファイルを元のファイルと照合し、WineでランチャーからTelnet接続を開いてタブを移動した。Windowsで試す場合は、展開先の `elder-terms-win64` フォルダーをPowerShellで開き、次のように起動する。

```powershell
.\elder-terms-terminal-win32.exe --launcher
```

`test-unc` ではWine専用の一時ディレクトリーを共有フォルダーに見立てる。Windowsの[共有ルートの属性取得](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfileattributesw)は失敗するため、共有直下に限り[ファイルの列挙](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-findfirstfileexw)で判定する。共有直下と読み取り専用フォルダーで内容を一覧表示できた。HTTPの試験では書き込み禁止の保存先を指定した。ファイルの要求後に失敗が表示され、保存先には何も残らなかった。

## 通信と実機試験の結果

### SSHの認証と中継

SSHではユーザーの既存のホスト鍵記録を照合する。Windowsでは未登録または変更されたホスト鍵を拒否する。試験では一時的な記録を指定し、異なるホスト鍵を拒否した後、正しい記録で再接続した。鍵を指定すると[公開鍵認証](https://api.libssh.org/stable/group__libssh__auth.html)を使い、暗号化した鍵にはパスフレーズを求める。指定がなければパスワードを求める。入力した秘密情報は接続設定に保存しない。

SSHとTelnetの中継には既存の `[ssh_proxy]` 設定を使う。Windowsでは[libsshの接続処理](https://gitlab.com/libssh/libssh-mirror/-/blob/libssh-0.12.2/src/client.c#L623-637)でProxyJumpが対象外になっている。そこで[転送用チャネル](https://api.libssh.org/stable/group__libssh__channel.html)を開いた。SSHの場合はさらに、送り元を照合したローカルのソケット対を通して接続先のホスト鍵を検証する。試験では中継サーバーのログに `direct-tcpip` が残り、F6の前後で接続先のプロセスIDが変わらないことを確認した。

### シリアルポートの検出と再接続

Windowsのシリアル設定では検出したCOMポートを選択できる。Refresh portsで再検出し、手入力すると古い選択を解除する。[GetCommPorts](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-getcommports)で取得できない場合は[QueryDosDeviceW](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-querydosdevicew)からCOM名を列挙する。WineでCOM77を検出して選択し、手入力も試した。

シリアル通信は試験専用の仮想ポートで検証した。Linuxは同じパスに新しい疑似端末を接続すると自動で復帰した。Windowsは `device=COM77`、`device_match_mode=path`、`carrier_detect=ignore` とし、115200bps、8ビット、パリティなし、ストップビット1で試した。[Wineのポート対応](https://github.com/wine-mirror/wine/blob/wine-9.0/dlls/mountmgr.sys/device.c#L1955-L1985)を試験専用の環境に登録した。仮想ポートの切断後に同じ番号の新しいポートへ手動で再接続できた。

### Windows 11実機で確認した接続

Windowsの初期試験で `zlib1.dll` が不足した。配布用と実機試験用の両方に追加した。録画に映り込んだ以前のエラー表示を閉じ、改めて実機で起動から終了まで試した。新しいエラー表示は発生しなかった。

Wine 9.0では[疑似コンソールのサイズ変更](https://github.com/wine-mirror/wine/blob/wine-9.0/dlls/kernelbase/console.c)がエラー120になったため、ローカル端末はWindows 11実機で確認した。親と子の両方で[モニターごとのDPI認識](https://github.com/wxWidgets/wxWidgets/blob/v3.2.8.1/docs/doxygen/overviews/high_dpi.md)が有効だった。移動前の出力を選択してコピーし、日本語の貼り付け、シェル変数の保持、行列数の変更を確認した。実機は英語入力、1920×1080の1画面、96dpiであり、日本語の貼り付けとIMEによる変換は区別した。

Windows 11実機で試験用のTelnetサーバーをループバックアドレスに限定して起動した。接続、ウインドウ移動、入力、サーバー側からの切断、再接続、再入力、終了を確認した。実機ではCOMポートの検出数が0件だった。仮想ポートの接続と交換はWineで試した。

Windows 11実機で[試験用SSHサーバー](../../../elder-terms-terminal/tests/cpp/wx-ssh-peer.cpp)に一時鍵で接続した。サーバーはループバックで1接続だけを受け付ける。コマンドは実行せず、SFTPから読み出せるのはメモリー上の `転送.bin` だけである。端末から `x` を送り、SFTPで読み出しを保留したままF6で端末を移した。同じシェルに `y` が届くとダウンロードが進み、69,023バイトすべてが一致した。暗号化した秘密鍵と中継の試験はWineで実行した。

### 受信中のキー入力と録画

Windows 11では、ローカルのPowerShellで3行目を書き換えながら、キーを受け取るたびに1行目の色とタイトルの連番を変更した。agent-roverで12キーを順に送り、色が変わった画面と連番を確認した。試験中の書き換えは400回だった。キー送出の依頼から変化した画面の取得と読み出しまでの中央値は389.310ms、最長は403.737msだった。

この値にはLinuxの試験機からWindowsへの遠隔操作、画像の転送、PNGの読み出し時間も含まれる。Windows内での入力遅延だけを分離していないため、[Linuxでの測定値](./plan33-linux-baseline.md)と大小を比較できない。再測定する場合は、次のように保存先を指定する。動画の対象はコンパクト表示とタブ操作である。

```bash
mkdir -p artifacts/plan33
ELDER_WX_WIN32_VIDEO="$PWD/artifacts/plan33/tabs-win11.mp4" \
ELDER_WX_WIN32_LATENCY_REPORT="$PWD/artifacts/plan33/input-win11.json" \
  make -C elder-terms-terminal -f Makefile.win32 test
```

## 回帰試験と修正した問題

Linuxの標準構成で `make test` を実行した。背景の透過を調べる2件で仮想ディスプレイを開けず、一括実行は終了コード2で終わった。この2件は個別に実行すると成功した。続いて同じリビジョンで `MESON_TESTTHREADS=3 npm test --workspace elder-terms-terminal` を実行し、端末の試験一式が終了コード0で完了した。

再実行を含むVitestの各パッケージの集計では共通部分231件、ランチャー126件、端末731件、転送175件が成功し、合計1,263件成功、12件スキップとなった。NFSの仮想マシンを使った試験と端末の遅延測定も完了した。

| LinuxのMeson試験 | 成功 | スキップ | 失敗 | 時間切れ |
| --- | ---: | ---: | ---: | ---: |
| 標準のGTK3構成 | 334 | 2 | 0 | 0 |
| wxGTKを有効にした構成 | 394 | 2 | 0 | 0 |

両構成の試験には共通の項目がある。スキップしたのはどちらも隔離した環境で有効にする[vsftpd](../../../elder-terms-file-transfer/tests/ftps-vsftpd-runner.mjs)と[Apache](../../../elder-terms-file-transfer/tests/webdav-apache-runner.mjs)の試験である。この2件はUbuntu 24.04のPodmanコンテナで別途実行した。wxGTK構成でビルドした試験プログラムで、vsftpdの32通りとApacheの39通りがすべて成功した。wx版のFTPSとWebDAVの転送試験はLinuxとWineで成功した。

WindowsではMinGW-w64でのビルド、Wineでの設定、通信、転送の各試験と、Windows 11実機での `test` が成功した。実機での確認範囲は[冒頭の表](#実装した範囲と残る確認)に示した。録画は作業環境の `artifacts/plan33/evidence` に保存した。Ubuntuでのランチャーと端末の同時表示は `ubuntu-wx-terminal.png`、マクロとリンクの編集欄は `ubuntu-wx-macros.png` と `ubuntu-wx-links.png`、ランプの点灯は `ubuntu-wx-indicators.mkv` に収めた。Linuxのタブ移動は `tabs.mkv`、コンパクト表示は `header.mkv`、Windows 11での両操作は `desktop-win11.mp4` で確認できる。

### Ubuntuで確認した共通画面の修正

[ランチャーの設定試験](../../../elder-terms/tests/wx-launcher-settings-test.cpp)では、共通の設定定義と画面上の項目を照合した。FTPSの6項目と、接続方式別の既定値85項目が抜けていたので追加した。ラベルと入力欄の位置、設定の継承、テーマの選択、マクロとリンクの保存順も調べた。[端末に設定を反映する試験](../../../elder-terms-terminal/tests/wx-terminal-actions.sh)では、テーマで69列、接続先で19行を指定し、シェルが19行69列を報告することを確かめた。

GTK3版のリンク設定試験では、保存の直後に一覧の行を撮影しようとすると、古い行の座標を取得できないことがあった。行番号で接続を選び、編集欄の接続名が切り替わったことを確認するようにした。修正後は10回連続で成功し、ランチャーの全体試験でも成功した。

共通ランチャーからローカルシェルを開くと、端末の表示からシェルが入力を受け取れるまでの間に、最初の文字が欠けることがあった。[起動直後の入力試験](../../../elder-terms-terminal/tests/wx-terminal-early-input.sh)では、Connectをクリックし、端末に触れずにBashにコマンドを送った。[フォーカスの試験](../../../elder-terms-terminal/tests/wx-terminal-focus.sh)では、端末とランチャーを行き来すると、シェルへのフォーカス通知とカーソルの塗りつぶしが両方とも切り替わった。

[ランプの録画試験](../../../elder-terms-terminal/tests/wx-terminal-indicators.mts)では、陰影のある丸いランプが並び、通信の間はSDとRDが点灯し、通信後には消灯することを確認した。接続中はCONNが点灯し続けた。

### 接続設定の保存と起動

共通ランチャーでは別の設定ディレクトリーを指定すると、画面に表示した継承値が接続時に反映されなかった。ポート番号を `global.ini` だけに指定したTelnet接続をLinuxとWineで試した。接続でき、保存後も接続先のINIにポート番号が書き込まれないことを確認した。

新しい接続先の種類をSSHに変えたとき、接続ボタンが無効だった。新しい接続先もボタンとF5の両方で保存して接続できるようにした。

Windows 11実機のランチャーでSSH、Telnet、シリアルの設定を作成した。SSHのポート番号70000は拒否され、2222で保存できた。再読み込み後に接続先を変更し、ファイルに反映されたことを3種類とも確認した。シリアル設定の保存では機器を開いていない。

### 移動後の入力とウインドウの終了

WindowsのSSHで暗号化した鍵を使うと、パスフレーズの入力後に端末へキー入力が届かなかった。認証後にフォーカスを戻し、F6の前後に同じSSHセッションが入力を受け取った。

F6で移したSSH端末に `after` と入力すると、`afer` と届く場合があった。ショートカット用のキーを離してから新しいタブへフォーカスを移すようにした。移動前後で入力内容が一致した。

複数のConPTYを閉じた後、Windows 11で終了処理中にアクセス違反が起きた。イベント処理を共有する参照をUIスレッドで管理し、スレッド終了時の後始末に依存しない形に改めた。複数タブを移して閉じた後も終了コードは0だった。

GTKのタイトルバーを追加した直後にSSH端末の初期タイトルが空になった。タイトルバーを取り付けてから選択したタブのタイトルを設定するようにした。SSH接続とSFTPの試験が再び通った。

[Telnetのポート継承試験](../../../elder-terms-terminal/tests/wx-terminal-telnet.sh)では、端末を閉じた後に接続一覧を確認するところでX11の `BadWindow` が42回中2回発生した。送受信の照合は完了していた。試験がウインドウを列挙している間に端末が破棄されたため、破棄の通知を待ってから元のランチャーが表示されていることを確かめるようにした。修正後はLinuxで72回連続して成功し、Wineでも直接接続、中継、ポート継承の3通りが通った。
