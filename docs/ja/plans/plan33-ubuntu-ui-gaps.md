# plan33 UbuntuのGTK3版と共通UI版の画面要素の差

[前回の機能差一覧](plan33-ubuntu-feature-gaps.md)を補う調査。2026年12月25日に、移植前のGTK3版（`c3a0f1c2`）と共通UI版（`363679aa`）を比較した。各節のL、T、D、A、Fで始まる番号は前回の項目を指す。

[設定項目と表示名の対照表](plan33-ubuntu-setting-labels.md)には、INIのキー、GTK3版の日本語名と英語名、共通UI版の接続別と全体設定の表示名、入力方法、タブ内の順番を並べた。

以下は33.8の移植前の記録である。移植後に確認した操作と残る違いは[33.8の移植と確認結果](./plan33-ubuntu-feature-gaps.md#338の移植と確認結果)にまとめた。

## 主な結果

| 調べた範囲 | 結果 |
| --- | --- |
| 接続別の設定欄 | 全接続方式を合わせて157項目の対応を確認。英語名が変わったのは109項目、同じなのは48項目 |
| 接続別の入力方法 | 共通UI版は接続名、接続方式、テーマを除く154項目に文字入力欄とInheritを配置。選択肢、色見本、ファイル参照、キーの直接取得などがなくなった |
| 名称の不一致 | 共通UI版の接続別と全体設定に共通する152項目のうち、74項目は大文字・小文字を区別しなくても名称が異なる。例えば、接続別のColumnsとRowsは全体設定ではwidthとheightになる |
| 全体設定 | GTK3版のアプリケーション専用4項目と接続の既定値153項目に対し、共通UI版は156項目。接続方式の既定値が抜けた。テーマ管理画面と情報ページもない |
| 接続方式ごとのタブ | GTK3版は通常3〜9枚。共通UI版は18枚が並び、接続先に関係のないタブも開ける。単独SFTPの設定を読むと編集全体が無効になる |
| 編集結果の食い違い | 別の接続の値が残る、入力しても保存されない、接続方式を戻すと入力が消える、という3つの事象を再現した |

接続別の157項目を、英語名と主な入力操作に分けて集計した。例えば「Font families」は同名のまま、フォントを選んで並べ替える欄から複数行の手入力に変わった。こうした項目は名前だけの比較では見落とす。

| 接続別の設定欄 | 主な操作が変化 | 同じ操作区分 | 計 |
| --- | ---: | ---: | ---: |
| 英語名が変化 | 72 | 37 | 109 |
| 英語名が一致 | 20 | 28 | 48 |
| 合計 | 92 | 65 | 157 |

操作区分は対照表の「操作の変化」による。既存接続では変更できなくなった名前と接続方式も変化に含めた。共通のInheritボタンの追加、入力値の検証や反映、タブ移動の違いはこの集計に含めていない。マクロ・リンク規則の個々の入力欄や補助ボタンも別に記載した。

## 画面と設定ファイルの食い違い

次の3点は、使い捨ての設定ディレクトリーで再現した。接続ボタンを押さずに確認できる。

| 操作 | GTK3版 | 共通UI版での観測 |
| --- | --- | --- |
| SSHのAを選び、ローカルのBに切り替えてSSHタブを見る | BではSSHタブを隠す | Bを選択中もAのアドレス `example.invalid` とユーザー名 `probe-a` が見えた。BのINIにはどちらもない。Bだけを開いた場合は空欄 |
| ローカル接続のSSHタブでServer addressに `127.0.0.2` を入力してCtrl+Sで保存する | 同じ入力欄を表示しない | Unsaved changesと表示される。保存するとLocalに戻り、未保存の表示が消えるが、INIにSSHのアドレスは記録されない |
| 新規ローカル接続で起動コマンドに `example-local` を入力し、Ctrl+4で接続方式をSSHに変えてからローカルに戻す | 接続方式を変えてもほかの設定を保持する処理がある | 破棄確認は出ず、入力したコマンドが空欄に戻った |

GTK3版では[選んだ接続方式を更新](../../../shared/src/settings-widget/settings-widget.cpp#L959)し、[該当するページだけを表示](../../../shared/src/settings-widget/settings-widget.cpp#L881)する。共通UI版では[全タブを作る](../../../elder-terms/src/wx-local-launcher.cpp#L846)一方、[選択時の値の更新](../../../elder-terms/src/wx-local-launcher.cpp#L445)と[保存前の読込](../../../elder-terms/src/wx-local-launcher.cpp#L510)は[接続方式ごとの対象欄](../../../elder-terms/src/wx-local-launcher.cpp#L244)に限る。[新規接続の方式変更](../../../elder-terms/src/wx-local-launcher.cpp#L962)では既定値を読み直す。

## アイコン、タイトルバー、色の選択（L13、L14、D06〜D08）

| GTK3版の要素 | 共通UI版での変化 |
| --- | --- |
| 接続アイコンのプレビュー、選択名、指定値のツールチップ、読込エラー | Iconに指定文字列を表示。プレビュー、表示名、読込時の説明がない |
| Choose icon…とDefault icon | 選択を開くボタンと既定アイコンへ戻す専用ボタンがない。文字入力とInheritがある |
| Emoji、Material (Black)、Material (White)、Glyphs Polyのサムネイル一覧 | 4種類の見出し、スクロールできる8列の一覧、候補名のツールチップ、[矢印キーによるグループ間の移動](../../../shared/src/settings-widget/connection-icon-picker.cpp#L280)がない |
| Search icons… | 名前・指定文字列による絞り込み、No matching iconsの表示、Enterで先頭候補を選ぶ操作、Escで閉じる操作がない |
| Choose image file… | PNG・JPEGを絞り込むファイル選択、現在の画像の選択状態、OpenとCancelがない |
| タイトル／ステータスバーの背景（Title and status bar background） | Exterior backgroundに改称。色なし・継承・カスタムの選択、現在色の見本、パレットとカスタム色の選択がない。初期表示は文字列 `none` |
| コンテンツの背景（Content background） | Backgroundに改称。背景の指定モードと色選択ボタンがない |
| 点灯時の色・消灯時の色（Active / Inactive indicator color） | Indicator color / Indicator off colorに改称。既定色と任意色の選択、点灯色・消灯色の見本がない。設定した色をランプに反映する処理は残る |
| 背景の混色（Background tint） | Background tint colorに改称。色の文字入力は残るが、併設されていた色選択がない |
| Compare colors | 補正前と現在の設定の比較、ANSI 16色とサンプル、暗い背景・明るい背景・接続背景の切替がない |
| 接続一覧と端末のタイトルバー、タブ一覧にある接続別アイコン | 各接続を画像で識別できない。トレイの接続一覧でも画像がない |

GTK3版では検索欄に `heart` を入力して候補が絞られることと、タイトル／ステータスバーの色見本から「Pick a Color」が開くことを確認した。共通UI版の同じ設定は文字入力欄だった。タイトルバーの背景色は、選択手段と端末への反映の両方に差がある。

参照したのは[アイコンの表示と画像選択](../../../shared/src/settings-widget/connection-icon-editor.cpp#L62)、[検索条件](../../../shared/src/settings-widget/connection-icon-picker.cpp#L221)、[候補とキー操作](../../../shared/src/settings-widget/connection-icon-picker.cpp#L413)、[4つの色設定](../../../shared/src/settings-widget/settings-widget.cpp#L2757)、[背景画像と混色](../../../shared/src/settings-widget/terminal-background-editor.cpp#L232)、[比較画面](../../../shared/src/settings-widget/terminal-color-preview.cpp#L99)、[共通UI版の入力欄](../../../elder-terms/src/wx-local-launcher.cpp#L315)、[ランプへの反映](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L448)。

## 接続別のタブと順序（L04、F01）

GTK3版では通常、次の組合せになる。「端末用6タブ」はTerminal、Terminal appearance、Transfer、Logging、Macro、Linksをこの順に指す。エラーのあるタブを修正のために表示する場合を除いた。

| 接続方式 | GTK3版で表示するタブ | 枚数 |
| --- | --- | ---: |
| ローカル | General、Local、端末用6タブ | 8 |
| TELNET | General、TELNET、SSH proxy、端末用6タブ | 9 |
| シリアル | General、Serial、端末用6タブ | 8 |
| SSH | General、SSH、SSH proxy、端末用6タブ | 9 |
| SFTP | General、SSH、SFTP、SSH proxy。SSH内ではTerminal typeも隠す | 4 |
| FTP、WebDAV、HTTP/HTTPS、SMB、NFS | General、該当する方式、SSH proxy | 各3 |

共通UI版では、General、Local、SSH、Telnet、Serial、FTP/FTPS、HTTP/HTTPS、WebDAV、SMB 2/3、NFS、SFTP、SSH proxy、Terminal、Appearance、Transfer、Logging、Macros、Linksの順に固定される。左右の矢印で表示範囲を移動する。接続方式を選ぶ欄にはSFTPがなく、SFTPタブがあることとは対応していない。

| 変化 | 詳細 |
| --- | --- |
| タブ名 | TELNET → Telnet、FTP → FTP/FTPS、SMB → SMB 2/3、Terminal appearance → Appearance、Macro → Macros |
| 接続方式の選択肢 | Local shell → Local。SSHが先に移動し、SFTPと継承値の選択肢がない。保存済み接続では欄が無効 |
| 最初に見えるページ | GTK3版で一覧から接続を選ぶとGeneral。共通UI版は方式別のページを開く。Ctrl+1でGeneralの名前欄へ移れる |
| Generalの先頭 | GTK3版は接続名、アイコン、テーマ、接続方式、起動キーの順。共通UI版は接続名、接続方式、テーマ、受信演出、自動終了、アイコンの順 |
| 項目の移動 | カーソル形状、点滅、BELの視覚通知の3項目がTerminal appearanceからTerminalへ移動。共通UI版のAppearanceにはない |
| 各方式の順序 | シリアルは機器と照合方式、SMBとNFSはアドレスと版の順序が逆。FTPでは暗号化と証明書エラーがディレクトリーより前に移った |
| 端末設定の先頭 | GTK3版は文字エンコーディング、外観はフォントファミリーから始まる。共通UI版では曖昧幅文字の幅と色フィルターがそれぞれ先頭。元の先頭項目はどちらも13番目 |

[GTK3版の接続方式](../../../shared/src/settings-widget/settings-widget.cpp#L2789)と[タブの構成](../../../shared/src/settings-widget/settings-widget.cpp#L6495)を、[共通UI版の接続方式](../../../elder-terms/src/wx-local-launcher.cpp#L676)、[外観タブへの振り分け](../../../elder-terms/src/wx-local-launcher.cpp#L69)、[タブ順](../../../elder-terms/src/wx-local-launcher.cpp#L846)と比較した。

## ランチャーで消えた操作と追加された操作（L02〜L10、A03〜A09）

| 場所 | GTK3版 | 共通UI版 |
| --- | --- | --- |
| 一覧と未選択時 | Terminal entriesの見出し、各行のアイコン、未選択時のSelect a connection or create a new one. | 名前だけの一覧。先頭の接続か新規編集画面を開く |
| 新規接続 | 一覧にNew connectionなどの重複しない名前を用意し、その場で編集 | 一覧の選択を外し、Generalの名前欄を空にする。タイトルにNew connectionと表示 |
| 既存接続の右クリック | Edit in text editor、Rename、Duplicate、Delete。F2でも名前を編集できる | 右クリックの接続管理メニューとF2による改名がない。保存済みの名前は読取専用 |
| 新規接続の右クリック | Save、Save and open in text editor、Rename、Cancel new connection | 新規行とそのメニューがない。下部のSaveはある |
| 下部ボタン | New、Save、Launch。通常、未変更時はSaveが無効 | New、Save、Connect。正常に読み込んだ直後もSaveが有効 |
| 編集の破棄 | Discard changes?にCancelとDiscard。外部変更時はファイルからの再読込と編集継続を選べる | Discard unsaved changes?にYesとNo。外部変更専用の選択画面はない |
| メインメニュー | ヘッダーのボタンにApplication settingsとAbout elder-terms | Connectionsメニューを追加。Application settingsはこちらへ移動。Aboutはこのメニューになく、トレイからは開ける |
| 接続メニューの追加 | 一覧操作と下部ボタンが中心 | New（Ctrl+N）、Save（Ctrl+S）、Reload（Ctrl+R）、Connect（F5）、Quit（Ctrl+Q）。GTK3版のランチャーを閉じるCtrl+Wと終了操作は区別が必要 |
| 入力欄への移動 | 同じメニューはない | Ctrl+1はConnection name、Ctrl+2とCtrl+3はFirst / Second connection setting、Ctrl+4は新規作成時のConnection type、Ctrl+5とCtrl+6はMacrosとLinks |
| Desktopメニュー | 設定画面で起動モードやホットキーを指定 | 利用可能な場合のみShow in system trayとGlobal shortcutのチェック項目を追加。設定値を保存する操作とは別 |
| 編集状況 | 入力欄、タブ、ボタンの有効状態で示す | タイトル先頭の `*`、Unsaved changes、Invalid settings、F5の動作説明を追加。ローカル以外では保存して接続する旨を表示 |
| 既定値・継承 | 既定値の出所を欄内やツールチップに表示。選択肢で継承に戻す欄、専用のResetやInheritがある欄もある | 値を `true`、`medium`、`none` などで表示。接続別では154個のInherit、全体設定では156個のDefaultを確認。出所の区別が見えにくい |
| 入力エラー | 行のエラーアイコンと説明、タブのエラー表示、保存・起動の制御 | 保存・接続時のステータス表示と一部の欄へのフォーカス移動が中心。対応する行・タブの印がない |

[GTK3版のメニューとボタン](../../../elder-terms/src/main-window.ui#L12)、[保存条件](../../../elder-terms/src/main.cpp#L428)、[新規作成](../../../elder-terms/src/main.cpp#L1217)、[右クリックの条件](../../../elder-terms/src/main.cpp#L2199)、[キー操作](../../../elder-terms/src/main.cpp#L2994)、[エラー表示](../../../shared/src/settings-widget/settings-validation.cpp#L37)を、[共通UI版の一覧とメニュー](../../../elder-terms/src/wx-local-launcher.cpp#L864)、[編集状態](../../../elder-terms/src/wx-local-launcher.cpp#L272)、[Desktopメニュー](../../../elder-terms/src/wx-launcher-desktop.cpp#L326)と比較した。

## アプリケーション設定（L01、L07〜L10、A04、A05、A09）

| GTK3版の要素 | 共通UI版での変化 |
| --- | --- |
| Applicationダイアログ | タイトルがApplication settingsに変わった。Application、Connection defaults、Themes、Aboutの4タブから、同じ階層の15タブに変わった |
| 表示言語 | System defaultと各言語名から選ぶ欄がない。ui languageへの文字入力。日本語指定時も共通UI版の設定ラベルは英語だった。変更後の再起動確認がない |
| 起動モード | 通常、バックグラウンドのみ、トレイのみ、トレイとメインウインドウという選択肢がない。startup modeへの文字入力 |
| アプリケーションを開くショートカット | キーの実入力、修飾キー表示、Resetから、open applicationへの文字入力とDefaultに変わった |
| 「New Window」で使用 | なし、保存済みの端末接続名の選択、参照先が見つからない場合の表示がない。new windowへの文字入力 |
| Connection defaults配下の17タブ | Generalの既定設定をApplicationへ統合し、接続方式の既定値を省略。Terminal appearanceとLinksにあった表示設定をTerminalへ統合。接続別ではHTTP/HTTPSとSMB 2/3、全体設定ではHTTPとSMBという別名を使う |
| Themes | 一覧、New、Duplicate、Delete、名前欄、使用中の接続と編集中の参照、配色プレビュー、テーマごとの編集画面がない。接続別のTheme選択欄は残る。NoneはNo themeに変わり、候補がなければ無効 |
| About | バージョン、ホットキー検出方式、etctlの利用可否がない。GTK3版は未編集でAboutを開くとSaveを隠し、CancelをCloseに替える |
| 保存時の表示 | GTK3版は全体設定とテーマの保存状況を示す。共通UI版では全体設定のSaveとCancel、エラー表示を提供。未変更時にもSaveが有効 |

[GTK3版の設定画面](../../../elder-terms/src/main.cpp#L627)、[選択項目](../../../shared/src/settings-widget/application-settings-widget.cpp#L146)、[テーマの操作](../../../shared/src/settings-widget/settings-preferences-widget.cpp#L195)、[情報とボタン](../../../elder-terms/src/main.cpp#L455)を、[共通UI版の対象項目](../../../elder-terms/src/wx-launcher-global.cpp#L59)、[15タブと入力欄](../../../elder-terms/src/wx-launcher-global.cpp#L133)、[テーマ選択](../../../elder-terms/src/wx-local-launcher.cpp#L369)と照合した。

## 接続方式別の選択肢と補助表示（L11、L12、L14、F02、F03）

| 方式 | GTK3版にある要素 | 共通UI版での変化 |
| --- | --- | --- |
| TELNET、SSH、FTP、WebDAV、SMB、NFS | アドレスの横にIP scan。探索範囲、検出したアドレスやホスト名、進捗、選択した値の転記 | 6か所のボタンと探索画面がない。Server addressへの手入力 |
| SSH、SSH proxy | 鍵の欄はどちらもIdentity file | SSHはPrivate key file、プロキシはIdentity file。GTK3版でもこの2欄はパス入力で、ファイル参照の欠落には数えない |
| SSH proxy | Use SSH proxyの選択、無効時の関連欄の無効化、SMB選択時の実験的機能の注意書き | Enabledへの手入力。接続先の欄が常に編集可能で、注意書きがない |
| シリアル | 機器の選択、デバイスパス・安定ID・物理ポートの3つの識別方式、Stable ID、USB serial number、Current device nodeの表示 | 機器一覧と安定ID・現在のノードの表示がない。USB serial numberは自動表示から手入力に変わった。Device match mode (by-id or path)の案内には物理ポートの `by-path` がない |
| シリアルの通信条件 | データビット、パリティ、ストップビット、フロー制御、接続監視信号の候補と説明 | 文字入力。DCD、CTS、DSRなどの説明が消えた。ボーレートは両版とも手入力 |
| FTP/FTPS | Encryptionで暗号化なし・明示的TLS・暗黙的TLSを選択。暗号化なしではTLS項目が無効。AUTHの優先順は明示的TLSだけ有効 | 項目名の括弧内に一部の値を列挙。選択と連動した有効・無効の切替がない |
| FTP/FTPS | データ接続方式の推奨値、TLSバージョン上下限、TLS互換性の候補。暗号リストのLibrary defaultとCustom | 入力欄だけが残り、推奨値や既定値を選ぶ操作がない |
| FTP/FTPS、HTTP、WebDAV | CA証明書を既定・カスタムから選び、Browse…で参照する。証明書エラー時の処理を選択 | CA certificate fileとCertificate failureへの入力。参照ボタンとモードの選択がない。接続時の証明書確認画面は別に存在する |
| HTTP、WebDAV | Connection URLの結果表示と未入力時の案内。認証なしではユーザー名、平文接続ではTLS関連の欄が無効 | URLのプレビューと条件別の入力制御がない。HTTPのBase URLとWebDAVのBase pathは別の項目 |
| SMB | 自動、SMB 1、2、3の候補、ポート139で使うNetBIOS名の説明、署名・暗号化の選択 | SMB 2/3、SMB version (auto, 2, 3)という表記から1が抜けた。共通の値検証は1も受け付ける。通信の可否は未検証 |
| NFS | v2・v3とv4.0で有効なパス、探索、MOUNTポートを切り替える。既知のパスと補助グループIDには継承・個別指定の選択がある | 全欄が並ぶ。複数行入力はできるが、版による入力制御とリストのモード選択がない。最初に開くパスを空欄にするとサーバールートになる旨の説明もない |

シリアルの[元の選択肢](../../../shared/src/settings-widget/settings-widget.cpp#L2885)にある `by-path` は、[共通の設定値の判定](../../../shared/src/serial-device-match.cpp#L21)にも残っている。ここでの差は[入力候補の案内](../../../elder-terms/src/wx-local-launcher.cpp#L711)にある。GTK3版では[ストップビットとフロー制御](../../../shared/src/settings-widget/settings-widget.cpp#L6138)に同じ行番号を指定している。対照表では両方を設定欄として数え、定義順に並べた。

GTK3版の[IP探索](../../../shared/src/settings-widget/settings-widget.cpp#L5865)、[シリアル情報](../../../shared/src/settings-widget/settings-widget.cpp#L6069)、[プロキシの有効条件](../../../shared/src/settings-widget/ssh-proxy-settings-editor.cpp#L55)、[FTP](../../../shared/src/settings-widget/settings-widget.cpp#L3130)、[HTTP](../../../shared/src/settings-widget/http-settings-editor.cpp#L63)、[WebDAV](../../../shared/src/settings-widget/webdav-settings-editor.cpp#L87)、[SMB](../../../shared/src/settings-widget/smb-settings-editor.cpp#L97)、[NFS](../../../shared/src/settings-widget/nfs-settings-editor.cpp#L70)を、[共通UI版の接続別入力欄](../../../elder-terms/src/wx-local-launcher.cpp#L699)と比較した。SMBの[設定値の判定](../../../shared/src/settings/smb-settings.cpp#L47)も確認した。

## 端末、外観、転送、ログの設定欄（L10、L14、T04〜T06、T09、T13）

| GTK3版の操作 | 共通UI版での変化 |
| --- | --- |
| 文字エンコーディングを候補から選ぶか手入力する。Backspace、カーソルキー、Enter/Return、曖昧幅文字の動作を選ぶ | 候補がなく、すべて文字入力。Enter/Return codeはReturn codeに短縮 |
| 履歴の管理方式を非圧縮、独自圧縮、DEFLATEから選ぶ | Scrollback compressionに値を入力。圧縮方式の説明がない |
| 拡大・縮小・BREAK・分離・並べ替え・前後移動の8欄でキーを押して記録する | 8欄ともshortcutからkeyに改称。修飾キーの途中表示、押したキーの取得、割当の重複の表示と専用Resetがない |
| 読み上げ、ブロックコピーの空白除去、ドッキングの許可を有効・無効から選ぶ | trueとfalseを入力。Screen reader accessはAccessibility enabledに変わった |
| BEL音源のSelect file、背景画像のSelect file、Clear image、Inherit | 2つの参照ボタンと画像の解除ボタンがない。パス入力とInheritが残る。画像を使わない指定と継承の区別が画面から分かりにくい |
| フォントの継承・個別指定、行ごとのフォント選択、追加、上下移動、削除 | Font familiesの複数行入力とInherit。行ごとの選択・並べ替え・削除ボタンがない |
| フォントズーム時に行列数かウインドウサイズを維持する選択、セルの縦位置、カーソルの形と点滅 | いずれも文字入力。Font size (DIP)の単位がなくなり、Terminal padding (DIP)はPadding dipに変わった |
| 背景モード、文字背景の透過、画像の配置、色フィルター、色覚補助、視覚通知の強さを候補から選ぶ | 候補と説明がなく、補正強度の範囲と不透明度の単位もラベルから消えた |
| テキスト送信時の改行追従、ZMODEMの自動開始、ログの有効化、ログ内容の選択 | 文字入力。Log contentはModeとなり、文字変換前のバイト列と変換後のUTF-8の区別を示す説明がない |
| 正規表現とOSC 8リンクの装飾をそれぞれ選ぶ | Linksの冒頭に文字入力欄が2つある。装飾なし、常時下線、ホバー時下線、検証結果による減光の選択肢がない |

[キーの取得](../../../shared/src/key-binding-input-widget.cpp#L226)、[音源参照](../../../shared/src/settings-widget/settings-widget.cpp#L4142)、[フォントの行操作](../../../shared/src/settings-widget/settings-widget.cpp#L4328)、[端末の候補名と説明](../../../shared/src/settings-widget/settings-presentation.cpp#L278)を、[共通UI版の設定欄](../../../elder-terms/src/wx-local-launcher.cpp#L797)と照合した。

## マクロとリンク規則（T14）

どちらの版にも、規則の追加、削除、上下移動、識別子と正規表現の編集がある。規則一覧の操作と、規則内で引数を並べ替える操作は別に調べた。

| 場所 | GTK3版 | 共通UI版 |
| --- | --- | --- |
| マクロの一覧 | Macro rulesの見出し、Add rule、Remove rule、Move up、Move down | 見出しなし。Add、Remove、Move up、Move down。未選択時にもRemoveが有効に見える |
| マクロの詳細 | Rule ID、Regular expression、Action。Send textではText to send、Run commandではCommandとArgumentsを表示 | Identifierに改称。Text or commandを共用し、Send textでもArguments (one per line)を表示。テキスト送信時の引数は規則に入らない |
| 両方の引数 | Add argument、引数ごとの入力、上・下・削除の各ボタン | 1行1引数の複数行入力に統合。空行は読み飛ばす |
| 新規規則の初期値 | マクロもリンクも正規表現は空。リンクのコマンドも空 | いずれも正規表現は `.*`。リンクのコマンドには `xdg-open` が入る |
| 規則の番号と削除後の選択 | 既存のrule番号の最大値を超える番号を使う。削除後に規則が残れば隣接行を選ぶ | rule1から空きを探す。削除後は選択を解除し、別行を選ぶまで詳細を無効化 |
| リンクの先頭 | Link actionsのEnabled / Disabled、Restore defaults、Rulesの見出し | Enable link actionsチェックボックスとInherit built-in links。Rulesの見出しがなく、復元ボタンが上下移動の右にある |
| リンクの認識元 | Recognition sourceのOSC 8 target / Visible terminal text。正規表現欄の前に配置 | OSC 8 / Terminal text。正規表現欄の後に移動 |
| リンクの境界 | Text boundariesでPartial matchとWhitespace, punctuation or line endsを選択。端末本文を認識するときだけ有効 | Match whole tokenチェックボックス。規則を選ぶとOSC 8の場合も編集可能 |
| パス検証 | Do not validate / Existing local file or directory。後者でのみPath templateを有効化 | None / Existing local path。Noneでもテンプレートを編集可能。展開後の絶対パスの説明がない |
| 検証結果 | 規則行や該当欄のエラー表示、コマンドや引数の説明 | 規則の保存・接続時にエラーをステータス欄へ表示。行ごとの印や専用の説明がない |
| 端末でのコマンド起動失敗 | [Macro command failed、Hyperlink command failed](../../../elder-terms-terminal/src/main.cpp#L208)のダイアログ | [標準エラー出力に記録](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L101)する。ダイアログがない |

[GTK3版のマクロ編集](../../../shared/src/settings-widget/settings-widget.cpp#L2280)、[追加時の初期値](../../../shared/src/settings-widget/settings-widget.cpp#L2549)、[リンクの入力条件](../../../shared/src/settings-widget/hyperlink-settings-editor.cpp#L297)、[リンクの初期値](../../../shared/src/settings-widget/hyperlink-settings-editor.cpp#L508)、[リンクの選択肢](../../../shared/src/settings-widget/hyperlink-settings-editor.cpp#L692)を、共通UI版の[入力と選択](../../../elder-terms/src/wx-launcher-rules.cpp#L44)、[画面構成](../../../elder-terms/src/wx-launcher-rules.cpp#L144)、[追加・削除](../../../elder-terms/src/wx-launcher-rules.cpp#L238)と比較した。

## 端末ウインドウとトレイ（T01〜T04、T13、T15、D01〜D05、D10、A08）

| 場所 | GTK3版 | 共通UI版 |
| --- | --- | --- |
| ヘッダー | 接続アイコン、接続名を含む題名、Application、Transfer | 接続アイコンと題名の接続名がない。ApplicationとTransferは残る |
| 複数端末の一覧 | 左の一覧に接続アイコン、タイトル、マウスを重ねると現れるClose。行をドラッグできる | 上部の横並びのボタン。タイトルは先頭24文字で、全文はツールチップ。個々の閉じるボタン、アイコン、ドラッグ先の表示がない |
| ステータス欄 | local terminal、接続先・ポート、シリアル回線条件、BREAKの送信結果など | 左端はF7 Compact modeという固定表示。右の通信ランプは残る |
| Applicationメニュー | Settings、About elder-terms。SettingsにはApply、Save、Cancel | Settingsと動作中の編集画面がない。Aboutは説明文だけで、バージョン・描画方式・その詳細がない |
| Applicationへの追加 | 同じメニュー項目はない | New tab with this connection、Next tab、Move to new window / Return to previous window、Compact mode、Zoom in、Zoom out、Copy、Paste、リモートのReconnect、Close tab |
| 右クリック | Copy、Paste、Send BREAK。Copy Linkはリンク上だけ。Pasteは貼り付け可能な状態とクリップボードを確認 | 4項目ともある。リンク外ではCopy Linkが無効表示で残る。Pasteはメニュー作成時に同じ可否判定を行わない |
| 切断通知 | 端末の本文に切断理由とReconnectを重ねる | ローカルでは端末を閉じる。SSH・Telnetでは本文を切断理由とReconnectの画面に置換。シリアルには同じ再接続ボタンがない |
| トレイ | Open elder-terms、Connections、Open windows、Application settings、About elder-terms、Quit | 基本の6項目と空一覧の案内は残る。接続一覧のアイコン、ショートカットの併記、同名ウインドウの識別情報が不足 |

[GTK3版のヘッダーと通知](../../../elder-terms-terminal/src/main-window.ui#L23)、[タブ行](../../../elder-terms-terminal/src/terminal-tab-row.cpp#L99)、[ステータス](../../../elder-terms-terminal/src/main.cpp#L508)、[右クリックの条件](../../../elder-terms-terminal/src/main-window.cpp#L251)、[トレイの接続名](../../../elder-terms/src/tray-backend.cpp#L1095)を、[共通UI版のヘッダー](../../../elder-terms-terminal/src/wx/terminal-caption-gtk.cpp#L15)、[タブ名](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L255)、[メニュー](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L486)、[ステータス](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L585)、[トレイ](../../../elder-terms/src/wx-launcher-desktop.cpp#L154)と比較した。

## 転送メニュー、ファイル転送、認証（F01〜F18、T13）

| 場所 | GTK3版 | 共通UI版 |
| --- | --- | --- |
| 端末のTransfer | 全方式にLog recordingのチェックとText (Send)。SSHではSFTPも表示 | ログの切替とテキスト送信がない。SSHではOpen SFTP（Ctrl+Shift+F）。ローカルでもModem transfer...（Ctrl+Shift+M）をメニューに追加する |
| 方式の選択 | ローカル以外に送信4項目、受信5項目。XMODEM 1K (send)、YMODEM-g (receive)、XMODEM CRC (receive)を含む | 別画面でXMODEM、YMODEM、ZMODEMの送受信6通りを選ぶ。左記の3つの派生方式は選べない |
| 送受信先 | ファイル・フォルダーの選択画面、対応する方式での複数選択、端末へドロップしたときの送信方法の選択 | Enter an absolute path.と入力欄。送信は1ファイル、受信はフォルダーを指定。XMODEMでは受信名が `received.bin` に固定される旨を表示 |
| 端末での転送中 | 端末上にTransferring...、進捗バー、Cancelを表示 | 別画面に状態の説明、Transfer、Cancel。終了時にCancelがCloseに変わる |
| 転送ウインドウ | 接続アイコン、ApplicationのSettingsとAbout elder-terms。左右の一覧と下の転送履歴の境界を動かせる | 接続アイコンとApplicationメニューがない。左右の一覧は等幅で、下に共通の操作ボタンが並ぶ |
| 各一覧 | LocalとRemoteのそれぞれにパス、Up、Refresh。Name、Size、Modifiedの3列。複数選択とドラッグ＆ドロップに対応 | パスとUpは各側に残る。名前のみの単一選択で、フォルダー名の末尾に `/` を付ける。Refreshは左右共通 |
| ファイルの右クリック | Send、Receiveのほか、選択先に応じてCalculate Hash Values、Open containing directory、Open this directory、New folder、Rename、Delete | 右クリックのメニューがない。送受信の名称がUpload、Downloadに変わり、Refresh、Cancelとともに下部に常設 |
| HTTPの右クリック | Receive as directory、Receive as file、Expand as HTML | ファイル・ディレクトリー・HTMLの扱いを指定する項目がない |
| Transferメニューの追加 | 転送ウインドウには同じメニューがない | Local files（Ctrl+1）、Remote files（Ctrl+2）、Remote directory（Ctrl+L）、Upload（Ctrl+U）、Download（Ctrl+D）、Refresh（F5）、Cancel（Ctrl+K）、Close（Ctrl+W） |
| 転送履歴 | Transfersで各行を展開。宛先、開始・終了時刻、成功・スキップ・失敗・未処理の件数、失敗したパス、Cancel、Retry as new job | 実行中の1件の進捗バーと状態表示、共通のCancel。履歴行、再試行ボタン、転送画面の通信ランプがない |
| 上書き・失敗時 | 同名ファイルにはCancel、Skip、Overwrite。エラーにはAbort、Skip、Retry | 既存ファイルを上書きしない。スキップや再試行を選んで続行する画面がない |
| FTP/FTPSの認証 | 転送画面内のUser name、anonymous、Password、Connect、Cancel | 別画面にユーザー名と接続先を `username@address` の形で示し、パスワードだけを求める。ユーザー名が空ならOSの名前を使う。匿名接続のボタンがない |
| HTTP、WebDAVの認証 | 認証時にユーザー名を入力できる | 認証が必要なときの入力欄はパスワードだけ。UbuntuのSSH端末では、これとは別に画面内の認証欄が残る |
| 証明書エラーの確認 | 転送画面内のAllow for this connectionとAbort connection | Certificate verificationダイアログのAcceptとReject。理由、発行者、有効期間、SHA-256の表示は残る |

端末では[元の転送メニュー](../../../elder-terms-terminal/src/main.cpp#L1865)と[転送中の表示](../../../elder-terms-terminal/src/main-window.ui#L200)を、[共通UI版のメニュー](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L495)、[方式の選択画面](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L162)、[Ubuntuでの転送処理の登録](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L329)と照合した。

転送画面ではGTK3版の[属性列](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L2906)、[右クリック](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L2992)、[設定](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L3350)、[分割表示](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L3498)、[転送履歴](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-job-view.cpp#L98)、[選択を求める処理](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L944)を、共通UI版の[一覧](../../../elder-terms-file-transfer/src/file-transfer/wx-transfer-window.cpp#L226)、[ボタンとメニュー](../../../elder-terms-file-transfer/src/file-transfer/wx-transfer-window.cpp#L282)と比較した。

認証は[GTK3版のFTP](../../../elder-terms-file-transfer/src/main.cpp#L492)、[証明書確認](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-certificate-prompt.cpp#L47)、[共通UI版の証明書確認とパスワード](../../../elder-terms-file-transfer/src/file-transfer/wx-file-profile.cpp#L35)、[UbuntuのSSH端末](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L138)を確認した。

## 確認範囲と方法

- 基準は移植前の `c3a0f1c2`。今回の画面の採取には、[npm run dev](../../../package.json#L16)と同じ通常のGTK3版 `.build/elder-terms/elder-terms` と、共通UI版 `artifacts/plan33/linux-wx/elder-terms-terminal/wx-terminal --launcher` を使った。GTK3版の設定画面のソース一式（`shared/src/settings-widget`）とランチャーの `main-window.ui` が移植前と同じことを確認した。ソースへのリンクは調査時の `363679aa` にある行を指す。
- Ubuntu 24.04.5 LTSの仮想X11画面（Xvfb、1680×1080、倍率1、Adwaita）で、試行ごとにホーム、設定先、D-Busセッションを分けた。英語表示を基準に、言語指定と全体設定の `ui_language` を日本語にした画面も採取した。
- 10方式それぞれの接続ファイルを用意し、両版で選択した。画面、アクセシビリティー機能（AT-SPI）から取得した項目名・表示状態、ソースの表示条件を照合した。GTK3版で非表示のタブは通常の表示数から除いた。言語を切り替えたときの共通UI版はローカル接続で確認した。
- アイコンの検索、タイトルバーの色選択、接続の切替と保存、新規作成時の入力消失は実際の画面で確認した。端末、トレイ、転送、認証の表と、条件によって有効になる設定の一部は実装の比較による。今回は各サービスへの実接続、実機でのシリアル通信、Wayland、Windowsを評価していない。
- この調査の単位は画面要素や操作。前回の66件には複数の操作をまとめたものがあり、今回の表示名や設定項目の件数とは合算しない。
