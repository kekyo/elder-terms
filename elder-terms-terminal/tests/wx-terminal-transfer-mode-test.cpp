// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#include "../src/wx/wx-terminal-transfer-dialog.h"
#include <cassert>

using namespace elder_terms;

int main() {
  const auto x128 = wx_terminal_transfer_mode(0);
  const auto y = wx_terminal_transfer_mode(1);
  const auto z = wx_terminal_transfer_mode(2);
  const auto xcrc = wx_terminal_transfer_mode(6);
  const auto x1k = wx_terminal_transfer_mode(7);
  const auto yg = wx_terminal_transfer_mode(8);
  assert(x128 && x128->protocol == TerminalTransferProtocol::xmodem &&
         x128->direction == TerminalTransferDirection::send &&
         x128->options.xmodem_packet_size == TerminalTransferXmodemPacketSize::bytes_128);
  assert(y && y->protocol == TerminalTransferProtocol::ymodem);
  assert(z && z->protocol == TerminalTransferProtocol::zmodem);
  assert(xcrc && xcrc->direction == TerminalTransferDirection::receive &&
         xcrc->options.xmodem_checksum_mode == TerminalTransferXmodemChecksumMode::crc);
  assert(x1k && x1k->direction == TerminalTransferDirection::send &&
         x1k->options.xmodem_packet_size == TerminalTransferXmodemPacketSize::bytes_1024);
  assert(yg && yg->direction == TerminalTransferDirection::receive &&
         yg->options.ymodem_variant == TerminalTransferYmodemVariant::g);
  assert(!wx_terminal_transfer_mode(9));
}
