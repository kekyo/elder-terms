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

X11では[ホットキー](../../../elder-terms/tests/hotkey-lifecycle.test.ts)と[トレイ](../../../elder-terms/tests/tray-lifecycle.test.ts)の試験を実行した。初回は測定中に実行ファイルが切り替わり、wxGTKの共有ライブラリが見つからずに11件が終了コード127で失敗した。変更前の基準には含めていない。

wxGTK版では保存後もショートカット入力欄にフォーカスが残り、Ctrl+Wを接続先のホットキーとして取り込む問題があった。保存できたら一覧にフォーカスを戻すように変更した。共有ライブラリを配置して再実行したところ、ランチャーの全11ファイルで126件が成功し、1件をスキップした。

WaylandではWeston上で画面配置と端末の移動を試した。GNOME、KDE Plasma、Swayでのホットキー登録やトレイ表示は未確認である。

## 33.2 wx端末の受信中の入力遅延

2026年12月24日に、接続設定を指定して起動できるようにしたwx端末をXvfbで測った。実行ファイルのSHA-256は`29e1754453afa8312c68fe6b295823fd8466a681d79da5bc5f1f530093bb2b01`。冒頭と同じ計測プログラムで実行ファイルだけを切り替えた。各条件とも12キーを送り、入力と画面上の応答の順序を確認した。

| 条件 | 送出から表示までの中央値 | 同95パーセンタイル | 送出から相手への到達までの中央値 | 同95パーセンタイル |
| --- | ---: | ---: | ---: | ---: |
| 既存GTK端末、出力なし | 16.478ms | 17.778ms | 1.150ms | 2.537ms |
| wx端末、出力なし | 16.249ms | 16.392ms | 0.531ms | 2.028ms |
| wx端末、行を書き換えながら受信 | 16.251ms | 32.508ms | 0.591ms | 3.398ms |
| wx端末、同じ条件でウインドウも録画 | 28.756ms | 38.237ms | 1.507ms | 5.638ms |

`overwrite`では10msごとに3行目を8回書き換えた。録画なしでは1キー目が届いた時点では更新前で、2キー目が届いた時点では88回、最後のキーが届いた時点では1056回更新していた。録画にはFFV1を使った。冒頭、中間、末尾の画像で、入力を示す色と行の書き換えを確認した。録画中の値には画像の取得と保存にかかった時間を含む。

既存GTK端末は設定で80列×24行とフォントサイズ12を指定した。wx端末が読み込むローカル設定はコマンドと端末種別で、画面の大きさとフォントは試作版の初期値を使う。サンプル数も少ないため、表は各条件の参考値として使う。

次の例ではwxGTKを有効にしたビルド先を`.build`とした。出力先はまだ存在しないディレクトリーを指定する。

```bash
make -C elder-terms-terminal/tests/performance all
mkdir -p artifacts/plan33
export ELDER_LATENCY_BINARY="$PWD/.build/elder-terms-terminal/wx-terminal"
measure_wx_terminal() {
  local destination="artifacts/plan33/$1"
  xvfb-run -a node elder-terms-terminal/tests/performance/run-latency.mts \
    "$destination" 0 plain "$2" 12 "$3" cairo off 0 on "$4" local
  node elder-terms-terminal/tests/performance/analyze-latency.mts "$destination"
}
measure_wx_terminal idle idle 0 none
measure_wx_terminal overwrite overwrite 12 none
measure_wx_terminal video overwrite 12 full
```

行を連続して追加する`append`では2キー目、スクロール領域を設ける`transcript`では1キー目で、所定の位置の色を10秒以内に確認できなかった。起動時の行数の変更やスクロールで色の位置が変わる可能性がある。入力の欠落と観測位置のずれは区別できていない。この2条件は集計から除いた。
