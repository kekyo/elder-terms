# plan33 Ubuntuの設定項目と表示名の対照表

[画面ごとのUI差異](plan33-ubuntu-ui-gaps.md)のうち、ランチャーの設定欄をINIのセクションとキーで対応づけた。2026年12月25日にGTK3版と共通UI版をUbuntu上で調べた。

以下は33.8の移植前の記録である。移植後に確認した操作と残る違いは[33.8の移植と確認結果](./plan33-ubuntu-feature-gaps.md#338の移植と確認結果)にまとめた。

## 読み方

GTK3版のタブごとに、接続別の157項目とアプリケーション専用の4項目を載せた。接続方式をまたいで同じキーを使う欄は1回だけ数えた。例えば各接続の列数は1項目、SSHとTELNETのアドレスは別のセクションなので2項目とした。マクロとリンクの個別規則、検索ボタン、設定キーのない補助表示は別表の対象とし、ここでは数えていない。

接続別の英語ラベルは、完全一致が48項目、変更が109項目だった。大文字と小文字、単位、括弧内の説明も比較に含めた。ラベルが同じでも、操作や値の反映に違いがある。例えば、Serialの「USB serial number」は機器情報の表示から手入力に変わった。

「対象外」はその画面に元からない項目、「欠落」はGTK3版の同じ画面にあった項目を指す。共通UI版の全体設定は156項目。GTK3版の「接続の既定値」にある接続方式の指定が抜けた。共通UI版では全体設定の「Default」と、接続別の「Inherit」を別の操作として扱う。

全体設定で両版にある156項目の英語名を比べると、52項目は大文字と小文字だけが変わり、104項目はそれ以外の違いもあった。共通UI版の接続別と全体設定に共通する152項目のうち、74項目は英字の大小を無視しても名前が異なる。例えば列数は接続別では「Columns」、全体設定では「width」となる。

操作の列では接続別の設定を比較し、冒頭の4項目だけは全体設定を比較した。「入力」は文字や数値の手入力、「選択」は候補からの選択を表す。共通UI版の全体設定は、すべて単一行か複数行の文字入力。個別のタブを開けることと、その接続で保存・適用できることは別に判定した。

各表の行はGTK3版の配置順。最終列は共通UI版で、そのタブの先頭から設定欄を数えた順番を「接続別 / 全体」で示す。例えば文字エンコーディングはGTK3版のTerminalでは先頭だが、共通UI版では接続別の13番目、全体設定の31番目にある。「—」は対応する欄がないことを表す。

[GTK3版の項目名と選択肢](../../../shared/src/settings-widget/settings-presentation.cpp#L30)、[接続別の画面](../../../shared/src/settings-widget/settings-widget.cpp#L5030)、[アプリケーションの画面](../../../shared/src/settings-widget/application-settings-widget.cpp#L301)を、[共通UI版の項目名](../../../elder-terms/src/wx-local-launcher.cpp#L55)、[方式別のキー](../../../elder-terms/src/wx-local-launcher.cpp#L158)、[方式別のラベル](../../../elder-terms/src/wx-local-launcher.cpp#L699)、[全体設定のラベル](../../../elder-terms/src/wx-launcher-global.cpp#L160)と照合した。日本語はGTK3版の表示を採録した。共通UI版では日本語を指定しても、今回調べた欄は英語のままだった。

## アプリケーション（`[general]`）

共通UI版の全体設定では「Application」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `ui_language` | 表示言語 | Display language | 対象外 | ui language | 選択 → 入力 | — / 2 |
| `startup_mode` | 起動モード | Startup mode | 対象外 | startup mode | 選択 → 入力 | — / 3 |
| `open_application` | アプリケーションを開くショートカット | Open application shortcut | 対象外 | open application | キー取得・リセット → 入力 | — / 4 |
| `new_window` | "New Window"で使用 | Use for "New Window" | 対象外 | new window | 選択 → 入力 | — / 1 |

## General（`[general]`）

共通UI版の接続別では「General」、全体設定では「Application」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `name` | 接続名 | Connection name | Connection name | 対象外 | 入力 → 新規のみ入力 | 1 / — |
| `icon` | 接続アイコン | Connection icon | Icon | 対象外 | 画像・一覧・検索 → 入力 | 6 / — |
| `theme` | テーマ | Theme | Theme | 対象外 | 選択のまま | 3 / — |
| `type` | 接続方式 | Connection type | Connection type | 欠落 | 選択 → 新規のみ選択 | 2 / — |
| `open_connection` | 接続を開くショートカット | Open connection shortcut | Open connection | 対象外 | キー取得・リセット → 入力 | 7 / — |
| `exterior_background` | タイトル／ステータスバーの背景 | Title and status bar background | Exterior background | exterior background | モード・色見本 → 入力 | 8 / 7 |
| `background` | コンテンツの背景 | Content background | Background | background | モード・色見本 → 入力 | 9 / 8 |
| `show_indicators` | 通信インジケーターを表示 | Show activity indicators | Show indicators | show indicators | 選択 → 入力 | 10 / 9 |
| `indicator_color` | 点灯時の色 | Active indicator color | Indicator color | indicator color | モード・色見本 → 入力 | 11 / 10 |
| `indicator_off_color` | 消灯時の色 | Inactive indicator color | Indicator off color | indicator off color | モード・色見本 → 入力 | 12 / 11 |
| `auto_close` | セッション終了時にウィンドウを閉じる | Close window when session ends | Auto close | auto close | 選択 → 入力 | 5 / 6 |
| `compact_mode` | コンパクトモード | Compact mode | Compact mode | compact mode | 選択 → 入力 | 15 / 14 |
| `receive_effect` | 受信時のタイトルバー演出 | Titlebar receive effect | Receive effect | receive effect | 選択 → 入力 | 4 / 5 |
| `show_border` | ウィンドウの左右にボーダーを表示する | Show window side borders | Show border | show border | 選択 → 入力 | 13 / 12 |
| `border_width` | ウィンドウ左右のボーダー幅（px） | Window side border width (px) | Border width | border width | 入力のまま | 14 / 13 |

## Local（`[local]`）

共通UI版の接続別では「Local」、全体設定では「Local」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `command_line` | 起動コマンド | Startup command | Command line (blank for the default shell) | command line | 入力のまま | 1 / 1 |
| `terminal_type` | 端末種別 | Terminal type | Terminal type (TERM) | terminal type | 入力のまま | 2 / 2 |

## TELNET（`[telnet]`）

共通UI版の接続別では「Telnet」、全体設定では「Telnet」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `address` | アドレス | Address | Server address | address | 入力・IP探索 → 入力 | 1 / 1 |
| `port` | ポート | Port | Port | port | 入力のまま | 2 / 2 |
| `terminal_type` | 端末種別 | Terminal type | Terminal type (TERM) | terminal type | 入力のまま | 3 / 3 |

## Serial（`[serial]`）

共通UI版の接続別では「Serial」、全体設定では「Serial」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `device_match_mode` | デバイス識別方式 | Device identification | Device match mode (by-id or path) | device match mode | 選択 → 入力 | 2 / 2 |
| `device` | デバイス | Device | Device | device | 選択 → 入力 | 1 / 1 |
| `device_usb_serial` | USBシリアル番号 | USB serial number | USB serial number | device usb serial | 情報表示 → 入力 | 3 / 3 |
| `baudrate` | ボーレート | Baud rate | Baud rate | baudrate | 入力のまま | 4 / 4 |
| `bits` | データビット | Data bits | Data bits | bits | 選択 → 入力 | 5 / 5 |
| `parity` | パリティ | Parity | Parity (n, e, o) | parity | 選択 → 入力 | 6 / 6 |
| `stop_bit` | ストップビット | Stop bits | Stop bits | stop bit | 選択 → 入力 | 7 / 7 |
| `flow_control` | フロー制御 | Flow control | Flow control (none, xon, hard) | flow control | 選択 → 入力 | 8 / 8 |
| `carrier_detect` | 接続監視信号 | Connection monitoring signal | Carrier detect (ignore, cd, cts, dsr) | carrier detect | 選択 → 入力 | 9 / 9 |

## SSH（`[ssh]`）

共通UI版の接続別では「SSH」、全体設定では「SSH」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `address` | アドレス | Address | Server address | address | 入力・IP探索 → 入力 | 1 / 1 |
| `port` | ポート | Port | Port | port | 入力のまま | 2 / 2 |
| `username` | ユーザー名 | User name | Username | username | 入力のまま | 3 / 3 |
| `identity_file` | 秘密鍵ファイル | Identity file | Private key file | identity file | 入力のまま | 4 / 4 |
| `terminal_type` | 端末種別 | Terminal type | Terminal type (TERM) | terminal type | 入力のまま | 5 / 5 |

## SFTP（`[sftp]`）

共通UI版の接続別では「SFTP」、全体設定では「SFTP」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `local_directory` | ローカルディレクトリ | Local directory | Local directory | local directory | 入力のまま | 1 / 1 |
| `remote_directory` | リモートディレクトリ | Remote directory | Remote directory | remote directory | 入力のまま | 2 / 2 |

## FTP（`[ftp]`）

共通UI版の接続別では「FTP/FTPS」、全体設定では「FTP/FTPS」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `address` | アドレス | Address | Server address | address | 入力・IP探索 → 入力 | 1 / 10 |
| `port` | ポート | Port | Port | port | 入力のまま | 2 / 11 |
| `username` | ユーザー名 | User name | Username | username | 入力のまま | 3 / 12 |
| `data_connection_mode` | データ接続方式 | Data connection mode | Data connection (passive, active) | data connection mode | 選択 → 入力 | 8 / 13 |
| `local_directory` | ローカルディレクトリ | Local directory | Initial local directory | local directory | 入力のまま | 6 / 14 |
| `remote_directory` | リモートディレクトリ | Remote directory | Initial remote directory | remote directory | 入力のまま | 7 / 15 |
| `tls_mode` | 暗号化 | Encryption | TLS mode (none, explicit, implicit) | tls mode | 選択 → 入力 | 4 / 1 |
| `tls_min_version` | TLSバージョンの下限 | Minimum TLS version | Minimum TLS version | tls min version | 選択 → 入力 | 10 / 3 |
| `tls_max_version` | TLSバージョンの上限 | Maximum TLS version | Maximum TLS version | tls max version | 選択 → 入力 | 11 / 4 |
| `tls_auth_order` | AUTHコマンドの優先順 | AUTH command preference | AUTH command preference | tls auth order | 選択 → 入力 | 12 / 5 |
| `tls_compatibility` | TLS互換性 | TLS compatibility | TLS compatibility | tls compatibility | 選択 → 入力 | 13 / 6 |
| `certificate_error_action` | 証明書検証の失敗時 | Certificate validation failure | Certificate failure (reject, prompt) | certificate error action | 選択 → 入力 | 5 / 9 |
| `ca_file` | CA証明書 | CA certificates | CA certificate file | ca file | 選択・入力・参照 → 入力 | 9 / 2 |
| `tls_cipher_list` | TLS 1.2以前の暗号 | TLS 1.2 and earlier ciphers | TLS 1.2 and earlier ciphers | tls cipher list | 選択・入力 → 入力 | 14 / 7 |
| `tls13_cipher_list` | TLS 1.3の暗号 | TLS 1.3 ciphers | TLS 1.3 ciphers | tls13 cipher list | 選択・入力 → 入力 | 15 / 8 |

## WebDAV（`[webdav]`）

共通UI版の接続別では「WebDAV」、全体設定では「WebDAV」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `scheme` | 接続の暗号化 | Connection security | Scheme (http or https) | scheme | 選択 → 入力 | 1 / 1 |
| `address` | アドレス | Address | Server address | address | 入力・IP探索 → 入力 | 2 / 2 |
| `port` | ポート | Port | Port | port | 入力のまま | 3 / 3 |
| `base_path` | 公開パス | Published path | Base path | base path | 入力のまま | 4 / 4 |
| `authentication` | 認証方式 | Authentication | Authentication (auto, basic, digest, none) | authentication | 選択 → 入力 | 5 / 5 |
| `username` | ユーザー名 | User name | Username | username | 入力のまま | 6 / 6 |
| `local_directory` | ローカルディレクトリ | Local directory | Initial local directory | local directory | 入力のまま | 7 / 7 |
| `remote_directory` | リモートディレクトリ | Remote directory | Initial remote directory | remote directory | 入力のまま | 8 / 8 |
| `ca_file` | CA証明書 | CA certificates | CA certificate file | ca file | 選択・入力・参照 → 入力 | 9 / 9 |
| `certificate_error_action` | 証明書検証の失敗時 | Certificate validation failure | Certificate failure (reject, prompt) | certificate error action | 選択 → 入力 | 10 / 10 |
| `connect_timeout_seconds` | 接続タイムアウト（秒） | Connection timeout (seconds) | Connection timeout (seconds) | connect timeout seconds | 入力のまま | 11 / 11 |
| `idle_timeout_seconds` | 無通信タイムアウト（秒） | Idle timeout (seconds) | Idle timeout (seconds) | idle timeout seconds | 入力のまま | 12 / 12 |

## HTTP/HTTPS（`[http]`）

共通UI版の接続別では「HTTP/HTTPS」、全体設定では「HTTP」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `base_url` | 基準URL | Base URL | Base URL (http or https) | base url | 入力のまま | 1 / 1 |
| `start_url` | 開始ページURL | Start page URL | Initial page | start url | 入力のまま | 2 / 2 |
| `authentication` | 認証方式 | Authentication | Authentication (none, auto, basic, digest) | authentication | 選択 → 入力 | 3 / 3 |
| `username` | ユーザー名 | User name | Username | username | 入力のまま | 4 / 4 |
| `local_directory` | ローカルディレクトリ | Local directory | Initial local directory | local directory | 入力のまま | 5 / 5 |
| `ca_file` | CA証明書 | CA certificates | CA certificate file | ca file | 選択・入力・参照 → 入力 | 6 / 6 |
| `certificate_error_action` | 証明書検証の失敗時 | Certificate validation failure | Certificate failure (reject, prompt) | certificate error action | 選択 → 入力 | 7 / 7 |
| `connect_timeout_seconds` | 接続タイムアウト（秒） | Connection timeout (seconds) | Connection timeout (seconds) | connect timeout seconds | 入力のまま | 8 / 8 |
| `idle_timeout_seconds` | 無通信タイムアウト（秒） | Idle timeout (seconds) | Idle timeout (seconds) | idle timeout seconds | 入力のまま | 9 / 9 |

## SMB（`[smb]`）

共通UI版の接続別では「SMB 2/3」、全体設定では「SMB」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `address` | アドレス | Address | Server address | address | 入力・IP探索 → 入力 | 2 / 2 |
| `version` | SMBバージョン | SMB version | SMB version (auto, 2, 3) | version | 選択 → 入力 | 1 / 1 |
| `port` | ポート | Port | Port | port | 入力のまま | 3 / 3 |
| `netbios_name` | NetBIOSサーバー名（ポート139） | NetBIOS server name (port 139) | NetBIOS name | netbios name | 入力のまま | 4 / 4 |
| `domain` | ドメイン | Domain | Domain | domain | 入力のまま | 5 / 5 |
| `username` | ユーザー名 | User name | Username | username | 入力のまま | 6 / 6 |
| `local_directory` | ローカルディレクトリ | Local directory | Initial local directory | local directory | 入力のまま | 7 / 7 |
| `remote_directory` | リモートディレクトリ | Remote directory | Initial remote directory | remote directory | 入力のまま | 8 / 8 |
| `require_signing` | 署名を必須にする | Require signing | Require signing (true, false) | require signing | 選択 → 入力 | 9 / 9 |
| `require_encryption` | 暗号化を必須にする | Require encryption | Require encryption (true, false) | require encryption | 選択 → 入力 | 10 / 10 |
| `connect_timeout_seconds` | 接続タイムアウト（秒） | Connection timeout (seconds) | Connection timeout (seconds) | connect timeout seconds | 入力のまま | 11 / 11 |
| `idle_timeout_seconds` | 無通信タイムアウト（秒） | Idle timeout (seconds) | Idle timeout (seconds) | idle timeout seconds | 入力のまま | 12 / 12 |

## NFS（`[nfs]`）

共通UI版の接続別では「NFS」、全体設定では「NFS」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `address` | アドレス | Address | Server address | address | 入力・IP探索 → 入力 | 2 / 1 |
| `version` | NFSの版 | NFS version | NFS version (2, 3, 4.0) | version | 選択 → 入力 | 1 / 2 |
| `filename_encoding` | ファイル名の文字コード | Filename encoding | Filename encoding | filename encoding | 入力のまま | 12 / 12 |
| `export_path` | 最初に開くexport（空欄: サーバールート） | Initial export path (empty: server root) | Initial export path (NFS 2/3) | export path | 入力のまま | 6 / 6 |
| `known_exports` | 既知のexport（1行に1パス） | Known exports (one path per line) | Known export paths (one per line) | known exports | モード・複数行 → 複数行 | 7 / 7 |
| `discover_exports` | exportの一覧を取得 | Discover exports | Discover exports (true, false) | discover exports | 選択 → 入力 | 8 / 8 |
| `namespace_path` | 最初に開くv4の公開パス（空欄: サーバールート） | Initial v4 namespace path (empty: server root) | Initial namespace path (NFS 4.0) | namespace path | 入力のまま | 9 / 9 |
| `known_namespace_paths` | 既知のv4公開パス（1行に1パス） | Known v4 namespace paths (one per line) | Known namespace paths (one per line) | known namespace paths | モード・複数行 → 複数行 | 10 / 10 |
| `discover_namespace` | v4の公開ツリーを探索 | Explore v4 public namespace | Discover namespace (true, false) | discover namespace | 選択 → 入力 | 11 / 11 |
| `local_directory` | ローカルディレクトリ | Local directory | Initial local directory | local directory | 入力のまま | 13 / 13 |
| `nfs_port` | NFSポート（0: 自動） | NFS port (0: automatic) | NFS port (0 for automatic) | nfs port | 入力のまま | 3 / 3 |
| `mount_port` | MOUNTポート（0: 自動） | MOUNT port (0: automatic) | MOUNT port (0 for automatic) | mount port | 入力のまま | 4 / 4 |
| `require_reserved_port` | 予約済みポートを必須にする | Require reserved source port | Require reserved source port (true, false) | require reserved port | 選択 → 入力 | 5 / 5 |
| `uid` | 利用者ID（-1: 現在のプロセス） | User ID (-1: current process) | User ID (-1 for current user) | uid | 入力のまま | 14 / 14 |
| `gid` | グループID（-1: 現在のプロセス） | Group ID (-1: current process) | Group ID (-1 for current group) | gid | 入力のまま | 15 / 15 |
| `supplementary_gids` | 補助グループID（1行に1個） | Additional group IDs (one per line) | Supplementary group IDs (one per line) | supplementary gids | モード・複数行 → 複数行 | 16 / 16 |
| `connect_timeout_seconds` | 接続タイムアウト（秒） | Connection timeout (seconds) | Connection timeout (seconds) | connect timeout seconds | 入力のまま | 17 / 17 |
| `request_timeout_seconds` | 要求タイムアウト（秒） | Request timeout (seconds) | Request timeout (seconds) | request timeout seconds | 入力のまま | 18 / 18 |

## SSH proxy（`[ssh_proxy]`）

共通UI版の接続別では「SSH proxy」、全体設定では「SSH proxy」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `enabled` | SSH proxyを使用 | Use SSH proxy | Enabled | enabled | 選択 → 入力 | 1 / 1 |
| `address` | アドレス | Address | Address | address | 入力のまま | 2 / 2 |
| `port` | ポート | Port | Port | port | 入力のまま | 3 / 3 |
| `username` | ユーザー名 | User name | Username | username | 入力のまま | 4 / 4 |
| `identity_file` | 秘密鍵ファイル | Identity file | Identity file | identity file | 入力のまま | 5 / 5 |

## Terminal（`[terminal]`）

共通UI版の接続別では「Terminal」、全体設定では「Terminal」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `encoding` | 文字エンコーディング | Character encoding | Encoding | encoding | 候補・入力 → 入力 | 13 / 31 |
| `backspace_code` | Backspaceコード | Backspace code | Backspace code | backspace code | 選択 → 入力 | 14 / 32 |
| `cursor_key_mode` | カーソルキーモード | Cursor key mode | Cursor key mode | cursor key mode | 選択 → 入力 | 15 / 33 |
| `return_code` | Enter/Returnコード | Enter/Return code | Return code | return code | 選択 → 入力 | 16 / 34 |
| `width` | 列数 | Columns | Columns | width | 入力のまま | 4 / 17 |
| `height` | 行数 | Rows | Rows | height | 入力のまま | 5 / 18 |
| `scrollback_lines` | スクロールバッファ行数 | Scrollback lines | Scrollback lines | scrollback lines | 入力のまま | 6 / 19 |
| `scrollback_compression` | 履歴バッファの管理方式 | Scrollback storage | Scrollback compression | scrollback compression | 選択 → 入力 | 7 / 20 |
| `bell_sound` | BELサウンド | BEL sound | Bell sound | bell sound | 入力・参照 → 入力 | 10 / 28 |
| `zoom_in_key` | 拡大ショートカット | Zoom in shortcut | Zoom in key | zoom in key | キー取得・リセット → 入力 | 17 / 35 |
| `zoom_out_key` | 縮小ショートカット | Zoom out shortcut | Zoom out key | zoom out key | キー取得・リセット → 入力 | 18 / 36 |
| `send_break_key` | BREAK送信ショートカット | Send BREAK shortcut | Send break key | send break key | キー取得・リセット → 入力 | 19 / 37 |
| `accessibility_enabled` | 端末本文の読み上げ | Screen reader access | Accessibility enabled | accessibility enabled | 選択 → 入力 | 9 / 27 |
| `block_copy_trim_trailing_spaces` | ブロックコピーの行末空白を除去 | Trim trailing spaces in block copies | Block copy trim trailing spaces | block copy trim trailing spaces | 選択 → 入力 | 8 / 21 |
| `ambiguous_width` | 曖昧幅文字の幅 | Ambiguous character width | Ambiguous width | ambiguous width | 選択 → 入力 | 1 / 1 |
| `docking_enabled` | 端末のドッキングを許可 | Allow terminal docking | Docking enabled | docking enabled | 選択 → 入力 | 12 / 30 |
| `undock_key` | 端末を分離するショートカット | Undock terminal shortcut | Undock key | undock key | キー取得・リセット → 入力 | 20 / 38 |
| `move_tab_up_key` | タブを上に移動するショートカット | Move tab up shortcut | Move tab up key | move tab up key | キー取得・リセット → 入力 | 21 / 39 |
| `move_tab_down_key` | タブを下に移動するショートカット | Move tab down shortcut | Move tab down key | move tab down key | キー取得・リセット → 入力 | 22 / 40 |
| `previous_tab_key` | 前のタブに切り替えるショートカット | Previous tab shortcut | Previous tab key | previous tab key | キー取得・リセット → 入力 | 23 / 41 |
| `next_tab_key` | 次のタブに切り替えるショートカット | Next tab shortcut | Next tab key | next tab key | キー取得・リセット → 入力 | 24 / 42 |

## Terminal appearance（`[terminal]`）

共通UI版の接続別では「Appearance」が中心で、移動した3項目には「（Terminal）」を添えた。全体設定ではすべて「Terminal」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `font_families` | フォントファミリー | Font families | Font families | font families | フォント一覧・選択 → 複数行 | 13 / 23 |
| `font_size_dip` | 文字サイズ（DIP） | Font size (DIP) | Font size | font size dip | 入力のまま | 12 / 22 |
| `font_zoom_mode` | フォントズーム時の動作 | Font zoom behavior | Font zoom mode | font zoom mode | 選択 → 入力 | 16 / 26 |
| `padding_dip` | 端末のパディング（DIP） | Terminal padding (DIP) | Padding dip | padding dip | 入力のまま | 14 / 24 |
| `grid_vertical_alignment` | セルの縦位置 | Vertical grid alignment | Grid vertical alignment | grid vertical alignment | 選択 → 入力 | 15 / 25 |
| `cursor_shape` | カーソルの形状 | Cursor shape | Cursor shape（Terminal） | cursor shape | 選択 → 入力 | 2 / 2 |
| `cursor_blink` | カーソルの点滅 | Cursor blinking | Cursor blink（Terminal） | cursor blink | 選択 → 入力 | 3 / 3 |
| `background_mode` | 背景モード | Background mode | Background mode | background mode | 選択 → 入力 | 4 / 9 |
| `cell_background_mode` | 文字背景の透過 | Cell background transparency | Cell background mode | cell background mode | 選択 → 入力 | 5 / 10 |
| `background_opacity` | 背景色の不透明度 (%) | Background opacity (%) | Background opacity | background opacity | 入力のまま | 6 / 11 |
| `background_tint_color` | 混色 | Background tint | Background tint color | background tint color | 色見本・入力 → 入力 | 7 / 12 |
| `background_tint_opacity` | 混色の不透明度 (%) | Tint opacity (%) | Background tint opacity | background tint opacity | 入力のまま | 8 / 13 |
| `background_image` | 背景画像 | Background image | Background image | background image | 入力・参照・解除 → 入力 | 9 / 14 |
| `background_image_opacity` | 画像の不透明度 (%) | Image opacity (%) | Background image opacity | background image opacity | 入力のまま | 10 / 15 |
| `background_image_fit` | 画像の配置 | Image placement | Background image fit | background image fit | 選択 → 入力 | 11 / 16 |
| `color_filter` | 色フィルタ | Color filter | Color filter | color filter | 選択 → 入力 | 1 / 4 |
| `color_vision` | 色の区別を補助 | Color discrimination | Color vision | color vision | 選択 → 入力 | 2 / 7 |
| `color_vision_strength` | 補正の強さ (0〜100) | Correction strength (0–100) | Color vision strength | color vision strength | 入力のまま | 3 / 8 |
| `visual_bell` | BELの視覚通知 | Visual BEL notification | Visual bell（Terminal） | visual bell | 選択 → 入力 | 11 / 29 |

## Transfer（`[transfer]`）

共通UI版の接続別では「Transfer」、全体設定では「Transfer」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `base_path` | 転送ベースディレクトリ | Transfer base directory | Transfer base directory | base path | 入力のまま | 1 / 1 |
| `text_send_bytes_per_second` | テキスト送信速度（バイト/秒） | Text send rate (bytes/s) | Text send bytes per second | text send bytes per second | 入力のまま | 2 / 2 |
| `text_send_follow_return_code` | テキスト送信時にEnter/Returnコードに従う | Follow Enter/Return code for text send | Text send follow return code | text send follow return code | 選択 → 入力 | 3 / 3 |
| `zmodem_autostart` | ZMODEM転送を自動開始する | Automatically start ZMODEM transfers | Zmodem autostart | zmodem autostart | 選択 → 入力 | 4 / 4 |

## Logging（`[log]`）

共通UI版の接続別では「Logging」、全体設定では「Logging」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `enabled` | ログを有効にする | Enable logging | Enabled | enabled | 選択 → 入力 | 1 / 1 |
| `base_directory` | ログディレクトリ | Log directory | Log directory | base directory | 入力のまま | 2 / 2 |
| `file_name_format` | ファイル名形式 | File name format | File name format | file name format | 入力のまま | 3 / 3 |
| `mode` | ログ内容 | Log content | Mode | mode | 選択 → 入力 | 4 / 4 |

## Links（`[terminal]`）

共通UI版の接続別では「Links」、全体設定では「Terminal」にある。

| キー | GTK3版の日本語名 | GTK3版の英語名 | 共通UI版の接続別 | 共通UI版の全体設定 | GTK3版から共通UI版への操作の変化 | 共通UI内の順番（接続別 / 全体） |
| --- | --- | --- | --- | --- | --- | --- |
| `regex_link_decoration` | regexリンクの表示 | Regex link display | Regex link decoration | regex link decoration | 選択 → 入力 | 1 / 5 |
| `osc8_link_decoration` | OSC 8リンクの表示 | OSC 8 link display | Osc8 link decoration | osc8 link decoration | 選択 → 入力 | 2 / 6 |
