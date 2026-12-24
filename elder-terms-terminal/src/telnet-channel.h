// elder-terms: A terminal application, inspired by personal computing in the 1990s.
// Copyright (c) Kouji Matsui. (@kekyo@mi.kekyo.net)
// Under MIT.
// https://github.com/kekyo/elder-terms/

#pragma once

#include "terminal-transport.h"

namespace elder_terms {

/**
 * Negotiates TELNET on an open byte stream and owns it until close.
 * @param wire Raw transport with read, write and close callbacks.
 * @param terminal_type Name reported in the terminal-type negotiation.
 * @param rows Initial row count.
 * @param columns Initial column count.
 * @param cancellation Stops the initial protocol exchange.
 * @return A channel that exposes terminal bytes and handles protocol replies.
 */
cardio::promise<TerminalTransport> start_telnet_channel(TerminalTransport wire,
    std::string terminal_type, std::size_t rows, std::size_t columns, cardio::cancellation cancellation);

}
