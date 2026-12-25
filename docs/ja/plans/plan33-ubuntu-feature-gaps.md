# plan33 UbuntuでのGTK3版と共通UI版の機能差

2026年12月25日調査。移植前の `main`（`c3a0f1c2`）と、調査時点の `feature/plan33`（`6bf05bd0`）を比較した。分岐元のGTK3版は別ディレクトリーでビルドした。ソースへの相対リンクと行番号は、調査時点の `6bf05bd0` に残っているGTK3版と共通UI版の実装を指す。

## 比較対象と読み方

GTK3版は [npm run dev](../../../package.json#L16) が起動する `.build/elder-terms/elder-terms` と、そこから開く端末、ファイル転送画面を対象とした。共通UI版は [wx-terminal --launcher](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L752) と、そこから開く各画面を対象とした。既存のGTK3画面をwxGTKに埋め込む試作版とWindows版は対象外とした。

Ubuntu 24.04上で、設定定義、画面の操作、保存したINI、接続時に読み直す値、接続後の処理を突き合わせた。外観だけの違いは除いた。背景の色補正、機器の検出、切断後の履歴などは利用者が指定した動作や取得できる情報が変わるため含めた。

表の「実測」は隔離したX11環境で確かめた事象を示す。それ以外はコードの比較結果で、全プロトコルの実機試験を意味しない。「未対応」は共通UIから使う経路が見つからないもの、「一部」は使える範囲が狭いもの、「挙動差」は同じ設定や操作で結果が異なるものを指す。項目数は利用者の操作単位で数え、複数のキーに共通する問題をまとめた。

## 機能差の内訳

| 対象 | 未対応 | 一部 | 挙動差 | 計 | うち実測あり |
| --- | ---: | ---: | ---: | ---: | ---: |
| ランチャーと設定の管理 | 1 | 8 | 5 | 14 | 3 |
| 端末の接続、入力、設定反映 | 2 | 6 | 7 | 15 | 10 |
| タブ、表示制御、通知 | 3 | 6 | 1 | 10 | 0 |
| デスクトップと外部操作 | 4 | 4 | 1 | 9 | 1 |
| ファイル転送と認証 | 6 | 9 | 3 | 18 | 1 |
| 合計 | 16 | 33 | 17 | 66 | 15 |

1つの原因が複数の操作に影響することがある。例えば、L04は接続を作成・変更する操作、F01は既存のSFTP接続を開く操作を扱う。修正が必要な箇所の数はこの表の件数と一致しない。

## 先に確認すべき影響

| 影響 | 該当箇所 |
| --- | --- |
| 保存するつもりのなかった接続先が書き換わる。外部で変更した内容と、画面上の古い値が食い違う | L02、L05、L06、L09 |
| 既存の設定で接続一覧が無効になる。単独SFTPやSSH経由のファイルサービスを開けない | L01、L04、F01、F02 |
| 端末へ送るキーやバイト列が変わる。アプリ側の操作にキーを取られる | T05〜T09 |
| 切断時に履歴や作業中の転送画面が失われる | T01〜T03、F05 |
| 動作中の設定変更、異なる端末の統合、一括転送などの作業を完結できない | T04、D01〜D04、F07〜F13 |

## ランチャーと設定の管理

| ID | GTK3版でできること | 共通UI版の結果 | 判定 |
| --- | --- | --- | --- |
| L01 | 全体の既定接続をSSHにし、個別にローカル接続を開く | 最初に `global.ini` をローカル専用として読み、`[general] type=ssh` だと一覧・保存・接続を無効にする。全体設定の種類欄もない | 挙動差・実測 |
| L02 | 新規接続や編集途中の値を保存せずに試す | ローカルは未保存のまま開ける。ほかの接続は新規作成・編集後のConnectまたはF5で先に保存する。保存を伴う旨はステータス欄に表示する。接続失敗時にも変更が残る | 挙動差・実測 |
| L03 | 初回に自動作成される「Local terminal」を開く | 接続ディレクトリーがない場合、空の一覧と新規編集画面で始まる。既定のシェル自体は起動できる | 挙動差・実測 |
| L04 | 保存済みの接続の種類を変更する。接続ごとに異なる方式を使う | 保存済みの種類は固定。新規作成時の種類一覧からも単独SFTPが抜けている。SFTPタブは初期ディレクトリーなどを編集する欄 | 一部 |
| L05 | 接続の名前変更、複製、削除。名前変更・削除時の「新しいウインドウ」の接続先の更新 | 新規作成、同名での保存、再読込はできる。既存の名前欄は編集できず、複製・削除と参照先の更新もない。Linuxでもコロンなどを含む名前や末尾がピリオドの名前を保存できない | 一部 |
| L06 | 一覧から既定のテキストエディターを開き、外部での変更・追加・削除・改名を検出する。編集と競合したら再読込か編集継続を選ぶ | エディター起動とディレクトリー監視がない。Ctrl+Rで手動再読込できるが、未保存内容の破棄確認だけになる | 一部 |
| L07 | テーマを作成、複製、改名、編集、削除し、使用中の接続を確認する | 既存テーマの選択・解除、値の継承、個別上書きは可能。テーマ自体を管理できない | 一部 |
| L08 | 全体設定の保存後、編集中の変更を残して既定値を反映する | 未編集時は再読込する。編集中は再読込せず、以前の継承値が残る | 挙動差 |
| L09 | 別の画面が既定値やテーマを変更したとき、古い状態での適用や起動を止める | GTK3版の保存前・起動前の照合がない。ローカルでは古い値を使い続け、別の種類では起動時に設定を読み直す場合がある | 挙動差 |
| L10 | 項目間の矛盾やキーの重複を入力中に検出し、問題の欄を示して適用・保存を止める | 各値や規則、一部の接続方式の検証はある。端末キー同士の重複などは保存前に横断検証しない。全体設定は未編集の不正値を残したまま別の欄を保存できる | 一部 |
| L11 | IPスキャンで候補を探し、接続先欄に転記する | SSH、Telnet、FTP、WebDAV、SMB、NFSの探索操作がない。アドレスの手入力は可能 | 未対応 |
| L12 | シリアル機器の一覧と抜き差しの通知から接続先を選び、機器・物理ポートを識別する | Ubuntuの共通画面には検出・更新がない。デバイスパス、照合方式、USBシリアル番号は手入力できる。接続中の機器監視とは別の機能 | 一部 |
| L13 | 接続アイコンを候補や画像から選び、一覧、ウインドウ、デスクトップで接続を識別する | アイコン指定の文字列は編集可能。選択・プレビュー、接続別の表示、デスクトップ項目への反映がない | 一部 |
| L14 | ファイル選択、色選択、設定値の候補から有効な値を選ぶ | CA証明書、ベル音、背景画像、色や列挙値などは主に文字列入力。ファイル参照や利用可能な選択肢を調べる機能がない | 一部 |

GTK3版の[初期接続の作成](../../../elder-terms/src/connection-repository.cpp#L122)、[GTK3版の起動引数](../../../elder-terms/src/main.cpp#L1941)、[接続管理](../../../elder-terms/src/main.cpp#L2199)、[外部変更監視](../../../elder-terms/src/main.cpp#L1401)、[既定値の更新](../../../elder-terms/src/main.cpp#L530) と、[共通版の読込](../../../elder-terms/src/wx-local-launcher.cpp#L409)、[一覧の初期化](../../../elder-terms/src/wx-local-launcher.cpp#L473)、[接続と保存](../../../elder-terms/src/wx-local-launcher.cpp#L565)、[名前と種類の制限](../../../elder-terms/src/connection-catalog.cpp#L313)、[全体設定の保存後の処理](../../../elder-terms/src/wx-local-launcher.cpp#L934) を比較した。

設定については [テーマ管理](../../../shared/src/settings-widget/settings-preferences-widget.cpp#L126)、[キー重複の検出](../../../shared/src/settings-widget/settings-widget.cpp#L1613)、[接続種類とアイコン](../../../shared/src/settings-widget/settings-widget.cpp#L5046)、[IPスキャン](../../../shared/src/settings-widget/settings-widget.cpp#L5865)、[色の選択](../../../shared/src/settings-widget/settings-widget.cpp#L5118)、[CA証明書の選択](../../../shared/src/settings-widget/settings-widget.cpp#L3273)、[ベル音の選択](../../../shared/src/settings-widget/settings-widget.cpp#L4142)、[機器の監視](../../../shared/src/settings-widget/settings-widget.cpp#L6910) を、[共通版の入力欄](../../../elder-terms/src/wx-local-launcher.cpp#L672)、[値の検証](../../../elder-terms/src/wx-local-launcher.cpp#L510)、[全体設定](../../../elder-terms/src/wx-launcher-global.cpp#L59)、[保存対象の判定](../../../elder-terms/src/connection-catalog.cpp#L539) と照合した。

## 端末の接続、入力、設定反映

| ID | GTK3版でできること | 共通UI版の結果 | 判定 |
| --- | --- | --- | --- |
| T01 | `auto_close=false` でローカルコマンド終了後も画面と出力を残し、終了状態を確認して再接続する | 設定にかかわらずローカルのタブを取り除く。最後のタブなら端末ウインドウも閉じる | 挙動差・実測 |
| T02 | SSH・Telnetを正常終了時に自動で閉じる。閉じない場合は表示内容を残して再接続する | 非シリアルのリモート接続は切断後に端末を破棄し、メッセージとReconnectボタンに置き換える。以前の出力を選択・コピーできない。再接続は保存済みの設定を読み直す | 挙動差・実測はTelnet切断時 |
| T03 | シリアル回線のキャリア待ち、機器待ち、手動再接続が可能な状態を区別する | 機器監視・再接続の共通処理と信号ランプは残る。待機中の理由を示すメッセージや、切断したシリアル端末での手動再接続の経路がない | 一部 |
| T04 | 動作中の端末から設定を開き、Applyで今回だけ反映、Saveで永続化、Cancelで未適用分を破棄する | 端末のメニューに設定画面がない。別のランチャーで編集しても既存セッションには適用できない | 未対応 |
| T05 | `zoom_in_key`、`zoom_out_key` を変更・無効化する | 拡大縮小は固定キーとCtrl＋ホイール。F8を拡大に割り当てても端末側に届いた | 挙動差・実測 |
| T06 | `send_break_key` で対応する接続へBREAKを送る | 設定したキーではBREAKを送信しない。対応する接続では右クリックメニューのSend BREAKを利用できるが、成功・失敗の表示がない | 一部・実測はTelnetのキー操作 |
| T07 | 端末内のアプリケーションでF6、F7を使う | F6はタブ移動、F7はコンパクト表示に割り当てられる。F7はGTK3版で届いたキー列が共通UI版では届かない | 挙動差・実測 |
| T08 | Shift+Insertでクリップボードを貼り付け、中クリックでX11の選択文字列を貼り付ける | Shift+Insertはキー列として届き、中クリックでは文字列が届かない。Ctrl+Shift+Vと右クリック貼り付けはある | 一部・実測 |
| T09 | 貼り付けにも `return_code`、`text_send_follow_return_code`、`text_send_bytes_per_second` を適用する | boxrigの貼り付けを直接呼ぶ。CRLF指定でもLFが届いた。GTK3版の送信速度制限、進捗、キャンセルの処理を通らない。速度は未計測 | 挙動差・実測は改行 |
| T10 | 行列数を省略したローカル端末を既定の80列24行で開く | 行列数を省略すると800×500のウインドウ内に収まる行列数を使う。試験では97列23行。ローカル接続の既定値も、ランチャー経由では `font_size_dip` が12から14に変わる。明示した行列数は両方で有効 | 挙動差・実測は行列数 |
| T11 | ローカル接続を `-c` で直接開いても、全体設定、テーマ、端末設定を適用する | 直接起動はローカルシェル用の定義だけで設定を読み込む。マクロ・リンクの別読込はある。明示した69列19行はランチャー経由でのみ反映された | 挙動差・実測 |
| T12 | 引数なしの端末でも全体設定を使う。一時設定を `-s` で重ねる | 引数なしはローカルシェルの組み込み値で起動し、`-s` に対応しない | 未対応 |
| T13 | 端末のメニューからログ記録を開始・停止する | 起動時のログ設定、記録、LOGランプはある。途中で記録を切り替えられない | 一部 |
| T14 | マクロやリンクの外部コマンド起動失敗をダイアログで確認する | 自動応答とコマンド実行の経路はある。失敗は標準エラー出力に書かれ、通常の画面から理由を確認できない | 一部 |
| T15 | セッション名、接続先・ポート、接続の状態を識別し、切断時の理由を参照する | ウインドウ名には主に端末が通知したタイトルを使う。同じタイトルの接続を区別しにくく、接続先の詳細や終了コードを確認できない場合がある | 一部・実測はタイトル |

根拠は [GTK3版の切断判定](../../../elder-terms-terminal/src/main.cpp#L452)、[状態と接続先の表示](../../../elder-terms-terminal/src/main.cpp#L508)、[切断時の処理](../../../elder-terms-terminal/src/main.cpp#L710)、[実行中の設定](../../../elder-terms-terminal/src/main.cpp#L817)、[キーとマウス](../../../elder-terms-terminal/src/main-window.cpp#L277)、[貼り付け時の送信処理](../../../elder-terms-terminal/src/main.cpp#L1351)、[BREAKのキー](../../../elder-terms-terminal/src/terminal-presentation.cpp#L174)、[送信結果の表示](../../../elder-terms-terminal/src/main.cpp#L1542)、[ログの切替](../../../elder-terms-terminal/src/main.cpp#L1836)、[起動設定](../../../elder-terms-terminal/src/main.cpp#L2619) にある。

共通UI版は [端末の初期化とマクロ・リンク・ログ](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L86)、[入力と貼り付け](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L165)、[キーの処理](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L79)、[切断時の処理](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L361)、[端末の破棄と再接続](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L405)、[端末メニュー](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L488)、[直接起動](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L732) を確認した。シリアルの [監視処理](../../../elder-terms-terminal/src/terminal-serial-transport.cpp#L215) と [監視後の再試行](../../../elder-terms-terminal/src/terminal-runtime.cpp#L714) は両版で共有する。

## タブ、表示制御、通知

| ID | GTK3版でできること | 共通UI版の結果 | 判定 |
| --- | --- | --- | --- |
| D01 | 動作中の別ウインドウをまとめる。ローカル、SSH、Telnet、シリアルを同じウインドウで使う | 同一接続からの新規タブと、F6での分離・元のウインドウへの復帰が中心。すでに開いている任意の2端末をまとめられない | 一部 |
| D02 | タブやタイトルバーをドラッグし、移動先を選ぶ。別プロセスの端末へも移す | タブのドラッグ、移動先の判定・表示、プロセス間の引き渡しがない。F6で選べる移動先は限定される | 一部 |
| D03 | 前後の端末に切り替え、タブの順を変更する。選択中の接続のキー設定を使う | クリックとCtrl+Tabで切替可能。前のタブ、順序変更、分離を含む5種類のキー割当を反映しない | 一部 |
| D04 | `docking_enabled=false` で移動元・移動先から除外する | 共通版のタブ作成・移動でこの設定を判定しない。GTK3版のドッキング操作自体もない | 挙動差 |
| D05 | `compact_mode` で初期表示を指定し、実行中の設定変更を保存する | F7とメニューで表示を変更できる。起動時に設定値を適用せず、変更も保存できない | 一部 |
| D06 | 接続ごとに外郭色、背景色、境界線の有無と幅を変え、接続を識別する | `exterior_background`、`background`、`show_border`、`border_width` を端末に適用する処理がない。ランプの色と表示設定は反映される | 未対応 |
| D07 | 背景と文字セルの描画方式、不透明度、着色、画像、画像の配置を設定する | 入力欄はあるが、画像の読込や背景設定の適用処理を呼ばない。画像を読み込めなかった理由も画面で確認できない | 未対応 |
| D08 | 色補正、明暗反転、色覚補助と強度を指定する | `color_filter`、`color_vision`、`color_vision_strength` を端末の色変換に使わない。パスの検証が済んでいないリンクや無効なリンクを薄く表示する処理もない | 未対応 |
| D09 | `bell_sound` で任意の通知音を指定し、`visual_bell` と `receive_effect` で通知の強さを変える | システムベル、タイトルのBEL表示、受信・ベルの視覚通知はある。指定音源と通知強度を使わない | 一部 |
| D10 | Aboutでバージョンを調べる。端末では描画方式、ランチャーではホットキーの登録方式も調べられる | 端末とトレイのAboutは固定の説明文。動作中のバージョンや描画方式、ホットキーの登録方式が分からない | 一部 |

[GTK3版のタブ操作](../../../elder-terms-terminal/src/terminal-tabs.cpp#L225)、[ウインドウ間の引き渡し](../../../elder-terms-terminal/src/main.cpp#L2326)、[キーの定義](../../../shared/src/settings/terminal-shortcuts.h#L25) を、[共通版のタブ作成](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L546)、[移動先の決定](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L673) と比較した。

表示と通知は [GTK3版の表示設定](../../../elder-terms-terminal/src/terminal-presentation.cpp#L255)、[リンクの検証状態](../../../elder-terms-terminal/src/terminal-links.cpp#L311)、[色補正](../../../shared/src/terminal-color-filter.cpp#L346)、[起動時の適用](../../../elder-terms-terminal/src/main.cpp#L2017)、[端末情報](../../../elder-terms-terminal/src/main.cpp#L1034)、[ランチャー情報](../../../elder-terms/src/main.cpp#L598) と、[共通版の表示設定](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L86)、[カーソルと選択](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L250)、[通知](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L283)、[タイトルバー](../../../elder-terms-terminal/src/wx/terminal-caption-gtk.cpp#L18)、[端末のAbout](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L533)、[トレイのAbout](../../../elder-terms/src/wx-launcher-desktop.cpp#L142) を照合した。

## デスクトップと外部操作

| ID | GTK3版でできること | 共通UI版の結果 | 判定 |
| --- | --- | --- | --- |
| A01 | 同じユーザーがもう一度ランチャーを起動すると、起動済みのランチャーを表示する | 同一セッションで別プロセスと別ウインドウが増え、同じ接続設定を同時に編集できる | 挙動差・実測 |
| A02 | `etctl open-application`、`open-connection` などで起動済みのランチャーや保存済み接続を操作する | 既存の制御ソケットを提供しない。従来のコマンドの宛先に共通版を指定できない | 未対応 |
| A03 | ログイン時の `--autostart` や設定画面、Aboutを開くコマンドライン要求を既存プロセスへ渡す | 対応する起動オプションと転送処理がない。起動時にトレイへ格納する設定とは別の機能 | 未対応 |
| A04 | 「新しいウインドウ」に使う接続を一覧で指定し、`--new-window` で開く | `new_window` の文字列は保存できるが、共通端末の起動引数に `--new-window` がなく、参照先を使わない | 未対応 |
| A05 | 接続ごとの `open_connection` を登録し、重複を検出する。設定変更時に登録し直す | X11でランチャーを開く `open_application` のみを起動時に登録。主キーは英数字またはF1〜F12。アプリ設定保存時には再登録しない | 一部 |
| A06 | Waylandで対応環境のポータルを使い、環境別のホットキー設定も行う | X11以外のグローバルキー登録、ポータルへの要求、外部ショートカットの設定・解除がない | 未対応 |
| A07 | デスクトップの対応状況に合わせてStatusNotifierItemとXEmbedを切り替え、トレイ側の状態変化を検知する | wxTaskBarIconが使える場合に限りトレイを提供。GTK3版の通知領域の検出・再登録処理を使わない。各デスクトップで実際に表示されるかは未確認 | 一部 |
| A08 | トレイで接続の種類、アイコン、ショートカットを確認する。同じ接続を複数開いた場合も目的の画面を選べる | 保存済みの接続と開いている画面を選べるが、主に名前と同一プロセス内のウインドウタイトルで列挙する。同名の端末を区別する付番や接続情報がない | 一部 |
| A09 | `ui_language` で表示言語を指定し、保存時に再起動を選ぶ | 設定値は保存できる。共通版には設定に基づく言語選択と再起動確認がない | 一部 |

根拠は [GTK3版の起動・制御](../../../elder-terms/src/main.cpp#L3295)、[コマンドライン](../../../elder-terms/src/main.cpp#L3458)、[etctl](../../../elder-terms/src/control-client.cpp#L186)、[新しいウインドウ](../../../elder-terms-terminal/src/main.cpp#L1978)、[ホットキー](../../../elder-terms/src/main.cpp#L964)、[ポータル](../../../elder-terms/src/hotkey-backend.cpp#L895)、[トレイ](../../../elder-terms/src/tray-backend.cpp#L228)、[表示言語の変更](../../../elder-terms/src/main.cpp#L530) にある。共通版は [起動処理](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L752)、[ホットキーの解釈](../../../elder-terms/src/wx-launcher-desktop.cpp#L51)、[トレイメニュー](../../../elder-terms/src/wx-launcher-desktop.cpp#L154)、[デスクトップへの登録](../../../elder-terms/src/wx-launcher-desktop.cpp#L296) を確認した。

## ファイル転送と認証

| ID | GTK3版でできること | 共通UI版の結果 | 判定 |
| --- | --- | --- | --- |
| F01 | `type=sftp` の保存済み接続から、シェルを開かずにSFTPを開始する | 既存INIを選ぶと「Unsupported connection type」と表示され、Connectが無効になる。SSH端末のCtrl+Shift+FからSFTPを開く経路はある | 未対応・実測は認証画面まで |
| F02 | SSHプロキシを介してFTP/FTPS、HTTP(S)、WebDAV、SMB、NFSを開く | 単独のファイルサービスはSSHプロキシが有効なら接続を明示的に拒否する。SSH・Telnet端末の中継経路とは異なる | 未対応 |
| F03 | FTP/FTPSの接続時にユーザー名を指定し、匿名接続も選べる。HTTP/WebDAVの認証時にもユーザー名を入力する | 設定したユーザー名か、空ならOSのユーザー名でパスワードだけを求める。FTPの匿名接続ボタンがない。証明書エラーの確認はある | 一部 |
| F04 | サービス別の初期フォルダー、`[transfer]` の `base_path`、ダウンロード先の順でローカル側を決める | 単独サービスは専用パスが空なら初期欄の `.` を使う。SSH端末から開くSFTPは設定したローカル・リモートの初期パスを渡さない。画面でパスは変更可能 | 挙動差 |
| F05 | SSH端末とSFTP画面の終了を別々に扱い、回線喪失時に転送画面から接続し直す | SSH端末の終了処理がSFTP画面も停止する。GTK3版のように転送画面側で独立して接続を再確立する処理がない | 挙動差 |
| F06 | 転送中の画面で設定を編集・適用・保存し、変更後の接続先に再接続する | 編集画面がない。単独サービスでRefreshによる再試行はできるが、設定変更にはランチャーで編集して開き直す必要がある | 一部 |
| F07 | 一覧でファイルサイズ・更新日時などを確認し、複数項目をまとめて選ぶ | 左右の一覧とフォルダー移動はある。名前中心の単一選択で、複数選択や属性列を使えない | 一部 |
| F08 | フォルダーを再帰的に転送し、複数ファイルをまとめて送受信する。選択したフォルダーを転送先にできる | 1回に1ファイルを送受信する。フォルダー全体を転送できず、転送先は現在開いているフォルダーに限る | 一部 |
| F09 | ペイン間や外部ファイルマネージャーとのドラッグ＆ドロップで転送する | Upload、Download、キー操作による転送に限られる | 未対応 |
| F10 | 転送をキューに追加し、ジョブ一覧で進捗、結果、取り消しを管理する | 実行中の1件の進捗表示とCancelはある。別の転送を予約したり、完了したジョブを一覧で確認したりできない | 一部 |
| F11 | 同名の宛先があればスキップ・上書き・中止、転送エラー時は再試行・スキップ・中止を選ぶ | 新規作成のみ。既存ファイルは保護するが、同じ画面内で上書きや衝突後の継続を選べない | 一部 |
| F12 | 対応するペインや接続方式で、フォルダー作成、改名、削除、ハッシュ確認、ローカルフォルダーを開く操作を行う | ファイル管理用のメニューと各操作がない | 未対応 |
| F13 | HTTPの応答をファイルとして受信するか、HTMLとして展開するかを明示的に選ぶ | 通常の参照と受信はできる。応答の解釈を手動で切り替える操作はない | 一部 |
| F14 | 接続ごとのテーマをファイルサービスにも適用する | 単独サービスでは方式別の設定とプロキシ設定を全体・接続の2層から読み込む。ランチャーで選択したテーマを適用し直さない | 挙動差 |
| F15 | 端末からテキストファイルを選択して送る。端末へファイルをドロップし、送信方法を選ぶ | 転送メニューにテキスト送信がなく、端末へのファイルドロップにも対応しない | 未対応 |
| F16 | XMODEMのブロックサイズ・受信時の検査方法、YMODEM-gなどを選ぶ | X/Y/ZMODEMそれぞれの手動送受信と中止はある。方式ごとの追加モードを選べない | 一部 |
| F17 | ZMODEMの開始要求を検出し、送受信を開始する | 自動開始処理が端末に登録されない。手動で開始する必要がある | 未対応 |
| F18 | ファイル選択画面で送受信先を決め、対応する方式では複数ファイルを選択する | 絶対パスを手入力する。送信は1ファイル、受信はディレクトリー指定で、XMODEM受信名は `received.bin` 固定 | 一部 |

接続方式と認証は [GTK3版のサービス選択](../../../elder-terms-file-transfer/src/main.cpp#L679)、[FTP認証と中継](../../../elder-terms-file-transfer/src/main.cpp#L467)、[HTTP](../../../elder-terms-file-transfer/src/http/http-application.cpp#L69)、[WebDAV](../../../elder-terms-file-transfer/src/webdav/webdav-application.cpp#L80)、[SMB](../../../elder-terms-file-transfer/src/smb/smb-application.cpp#L109)、[NFS](../../../elder-terms-file-transfer/src/nfs/nfs-application.cpp#L54) と、[共通版の認証](../../../elder-terms-file-transfer/src/file-transfer/wx-file-profile.cpp#L54)、[方式と設定の読込](../../../elder-terms-file-transfer/src/file-transfer/wx-file-profile.cpp#L117) を比較した。

初期ディレクトリーとSFTPは [GTK3版のパス選択](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-paths.cpp#L49)、[端末とSFTPの寿命](../../../elder-terms-terminal/src/main.cpp#L249)、[SFTP再接続](../../../elder-terms-terminal/src/main.cpp#L1639)、[共通版のSFTP起動](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L379)、[終了処理](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L78) を確認した。

転送操作は [衝突とエラーの処理](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L910)、[ドラッグ＆ドロップ](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L2437)、[一覧と項目操作](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L2885)、[設定とジョブ一覧](../../../elder-terms-file-transfer/src/file-transfer/file-transfer-window.cpp#L3262) を、[共通版の転送対象](../../../elder-terms-file-transfer/src/file-transfer/wx-transfer-window.cpp#L112)、[画面の操作](../../../elder-terms-file-transfer/src/file-transfer/wx-transfer-window.cpp#L226)、[実際の書込み](../../../elder-terms-file-transfer/src/file-transfer/wx-transfer-job.cpp#L284) と照合した。

端末からの送受信は [GTK3版のファイル選択](../../../elder-terms-terminal/src/main.cpp#L1156)、[自動開始](../../../elder-terms-terminal/src/main.cpp#L1304)、[ファイルドロップ](../../../elder-terms-terminal/src/main.cpp#L1398)、[転送メニュー](../../../elder-terms-terminal/src/main.cpp#L1865) と [共通版の転送ダイアログ](../../../elder-terms-terminal/src/wx/terminal-app.cpp#L162) を比較した。

## Ubuntuでの再現条件と観測値

Ubuntu 24.04.5 LTSで、Xvfbの画面を1540×980、倍率を1、テーマをAdwaita、ロケールを `C.UTF-8` に設定した。試験ごとにホーム、設定ディレクトリー、D-Busのセッションを分けた。普段使っている接続や認証情報は使用していない。

GTK3版は `c3a0f1c2` の `.build/elder-terms/elder-terms`、共通UI版は `artifacts/plan33/linux-wx/elder-terms-terminal/wx-terminal --launcher` を起動した。直接起動の試験ではそれぞれ `elder-terms-terminal -c` と `wx-terminal -c` に接続ファイルを渡した。行列数やピクセル数はフォントや表示環境に依存する。

| ID | 条件と操作 | GTK3版 | 共通UI版 |
| --- | --- | --- | --- |
| L01 | `global.ini` の `[general]` を `type=ssh` とし、個別の `type=local` を開く | 80列24行で起動 | Invalid settingsとなり一覧が無効 |
| L02 | 保存済みのTelnet接続のアドレスを `127.0.0.2` から `127.0.0.1` に編集。ポート1のまま保存操作をせず、GTK3版はLaunch、共通UI版はF5で接続を試す | 起動引数 `-s` の一時ファイルだけが変更後の値。元のINIのアドレスは変更前のまま | 接続失敗後も元のINIに変更後のアドレスが残る |
| L03 | 接続ディレクトリーがない状態で起動 | `Local terminal.ini` を作成 | 新規編集画面。ファイルは未作成 |
| A01 | 同じ画面とセッションで、ランチャーを続けて2回起動 | 2つ目のプロセスは終了。ウインドウは1つ | 2つのプロセスとウインドウが残る |
| F01 | `[general]` に `type=sftp`、`[ssh]` に `address=127.0.0.1` と `port=1` を指定 | SFTP専用画面が開き、SSHのユーザー名を要求 | 選択時に未対応の接続種別と表示。接続不可 |
| T01、T10、T15 | ランチャーから `auto_close=false` のローカルコマンドで `stty size` を記録し、タイトルを `probe-active` にして終了 | 24行80列。タイトルに接続名が付き、終了後はDisconnected表示と出力が残る | 23行97列。タイトルは `probe-active`。終了後はランチャーだけ残る |
| T10、T11 | `[terminal]` に `width=69`、`height=19`、`font_size_dip=14` を指定 | ランチャーと直接起動の両方で19行69列 | ランチャーでは19行69列、直接起動では27行111列 |
| T05、T07 | 80列24行で `zoom_in_key=F8` にしてF8、F7を押す | F8で拡大し、F7は `ESC[18~` として届く | F8が `ESC[19~` として届き、F7でコンパクト表示が切り替わる |
| T08、T09 | `[terminal] return_code=crlf` と `[transfer] text_send_follow_return_code=true` を指定し、2行の文字列を貼り付ける | Shift+InsertとCtrl+Shift+Vはともに `a\r\nb`。中クリックで選択文字列も届く | Shift+InsertはInsertのキー列、Ctrl+Shift+Vは `a\nb`。中クリックでは文字列が届かない |
| T02、T15 | 直接起動でループバックのTelnet試験用サーバーからタイトルと本文を受信し、サーバーから正常切断 | `auto_close=true` では自動終了。falseでは本文、接続名、切断表示、Reconnectが残る | どちらの値でも本文が消え、切断メッセージとReconnectに置き換わる |
| T06 | 同じTelnet接続で `send_break_key=F12` を指定し、F12を押す | サーバーがBREAKを示す16進数の `ff f3` を受信 | サーバーがF12のキー列 `1b 5b 32 34 7e` を受信 |

ローカル端末の入力は `stty raw -echo` で端末ドライバーによる変換とエコーを止め、受信したバイト列を記録した。通常のクリップボードにはLFで区切った2行、X11の選択領域には `MIDDLE` を用意した。F8、F7、Shift+Insert、Ctrl+Shift+V、中クリックを順に試し、貼り付け操作の後にそれぞれ区切りの `x`、`y`、`z` を入力した。共通UI版では表示を戻すため、F7をもう一度押した。以下ではエスケープ文字を `ESC`、復帰を `\r`、改行を `\n` と表す。

```text
GTK3版     ESC[18~a\r\nbxa\r\nbyMIDDLEz
共通UI版   ESC[19~ESC[2;2~xa\nbyz
```

## 差として数えなかった機能と未確認の範囲

共通ランチャーには[マクロとリンクの編集画面](../../../elder-terms/src/wx-local-launcher.cpp#L818)があり、起動した端末にも[自動応答、リンク操作、ログ記録](../../../elder-terms-terminal/src/wx/terminal-gtk.cpp#L106)の処理がある。カーソルと矩形選択、余白、曖昧幅文字の設定、明示した行列数も反映する経路を確認した。ランチャーを残してローカル端末を開く操作もできた。これらの機能全体を未対応とは数えず、起動方法や操作によって差がある部分だけを表に記した。

今回の通信試験はローカル端末とループバックのTelnetに限った。単独SFTPは認証画面まで確認した。SSHの実サーバー、各ファイルサービスの転送、実機のシリアル機器、Waylandや各デスクトップの通知領域では動作を照合していない。共通の処理を使う箇所も含め、表にない条件での動作がすべて一致するかは未確認である。
