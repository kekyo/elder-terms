# plan33.1 Linux版の比較基準

2026年12月24日に、実装変更前の端末とランチャーを確認した。計測対象は`feature/plan33`の`dcf4f32f`にあるLinux版のビルド済みアプリケーションである。端末の実行ファイルのSHA-256は`755f7651346fc23fa921c8c5b30f652f344259fd2616f197d1829c4c9785374e`だった。以降の段階では同じ入力条件で計測し、この値と操作結果を比較する。

## 入力から画面反映までの時間

[既存の計測プログラム](../../../elder-terms-terminal/tests/performance/run-latency.mts)を使い、Xvfb上の端末に12回キーを送った。各キーについて、相手のプログラムが入力を受け取る時刻と、応答を画面の画素から観測できる時刻を記録した。[集計プログラム](../../../elder-terms-terminal/tests/performance/analyze-latency.mts)が全12件の順序と欠落を検査した。SSHでは試験用サーバーと一時鍵を使い、普段の接続設定や外部のサーバーには触れていない。

| 条件 | Local | SSH |
| --- | ---: | ---: |
| キー数 | 12 | 12 |
| 送出から画面上の応答までの中央値 | 16.478ms | 32.610ms |
| 同じ時間の95パーセンタイル | 17.778ms | 64.442ms |
| 送出から相手プログラムへの到達までの中央値 | 1.150ms | 1.417ms |
| 同じ時間の95パーセンタイル | 2.537ms | 41.617ms |

どちらも80列×24行、フォント12、Cairo描画、履歴0行、出力負荷なし、リンク表示ありの条件である。区間計測と動画撮影は無効にした。計測したのは画素であり、物理モニターでの表示完了時刻ではない。12件の95パーセンタイルは最大値と等しくなるため、分布の比較には追加の反復が必要である。LocalとSSHの数値も1回ずつの参考値として扱う。

再計測するときは次のコマンドを使う。出力先のディレクトリーは事前に存在しない名前にする。記録された`configuration.json`には設定と実行ファイルのハッシュが入り、`summary.json`に各キーと集計値が入る。

```bash
xvfb-run -a node elder-terms-terminal/tests/performance/run-latency.mts artifacts/plan33/baseline-local 0 plain idle 12 0 cairo off 0 on none local
node elder-terms-terminal/tests/performance/analyze-latency.mts artifacts/plan33/baseline-local
xvfb-run -a node elder-terms-terminal/tests/performance/run-latency.mts artifacts/plan33/baseline-ssh 0 plain idle 12 0 cairo off 0 on none ssh
node elder-terms-terminal/tests/performance/analyze-latency.mts artifacts/plan33/baseline-ssh
```

## シェル内の問い合わせとタブ移動

[既存のドッキング性能試験](../../../elder-terms-terminal/tests/terminal-docking-performance.mts)をLocal端末で実行した。同じシェルのプロセスIDが移動前、移動先、戻った後の3段階で一致した。端末からカーソル位置を問い合わせて応答を受け取る時間を、各段階で28回測った。最初の4回を除いた中央値は、移動前0.20ms、移動先0.13ms、戻った後0.41msだった。

64KiBの出力と問い合わせを合わせた中央値は、順に3.84ms、4.68ms、4.16msだった。こちらは各段階で12回測り、最初の1回を除いている。この試験は端末内の往復時間を測るもので、前節のキー送出から画面反映までの時間とは測定区間が違う。

[SSHとSFTPのドッキング試験](../../../elder-terms-terminal/tests/terminal-docking-ssh.sh)も成功した。試験は同じSSHシェルの継続を確認し、タブを移す前後にSFTPで同じファイルを受け取って内容を比較する。[Waylandのドッキング試験](../../../elder-terms-terminal/tests/terminal-docking-wayland.mjs)はWeston上で成功した。両試験とも終了時に一時D-BusやX11の接続終了メッセージが出たが、終了コードは0だった。

## ランチャーとデスクトップ連携

X11のホットキーとトレイには[ホットキーのライフサイクル試験](../../../elder-terms/tests/hotkey-lifecycle.test.ts)と[トレイのライフサイクル試験](../../../elder-terms/tests/tray-lifecycle.test.ts)を使う。両試験を起動した後、同じ作業ツリーで新しいランチャーのビルドが始まった。実行ファイルがwxGTKの共有ライブラリを要求する版に切り替わり、ライブラリが見つからず11件が終了コード127で失敗した。このため試験全体を現行版の基準として採用できない。11件の失敗を製品のホットキーやトレイの不具合とは扱わず、ビルドが終わって環境を整えた時点で再実行する。

新しいランチャーをビルドする前の全体試験ログは`/tmp/elder-terms-plan33-update.cxpuka5m/full-test.log`にある。ランチャーの11試験ファイルのうち、ホットキーとトレイを含む10ファイルは成功した。失敗したのは別のリンク設定の画面取得試験1件である。このログはX11での既存機能の参考記録とし、各デスクトップ環境での実機操作の代わりにはしない。

Waylandでは利用できるホットキー登録方式とトレイのホストがデスクトップ環境ごとに異なる。Weston上のタブ移動の成功を、GNOME、KDE Plasma、Swayなどでのホットキーやトレイの動作確認とは扱わない。

実際のキーボードでの入力感、IME変換、物理モニターでの表示、各デスクトップ環境のトレイとホットキー、外部SSHサーバーとの接続はこの基準測定では未確認である。後の段階で利用者が操作できるLinux版を検証するとき、環境名、表示倍率、接続設定、入力データ、試験結果をこの記録に追加する。
