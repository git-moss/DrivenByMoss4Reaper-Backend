// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_MIDI_MESSAGES_H_
#define _DBM_MIDI_MESSAGES_H_

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>

/* ──────────────────────────────────────────────────────────────── */
/* Maximum length of a SysEx message                                */
/* ──────────────────────────────────────────────────────────────── */
constexpr std::size_t kSyx64k_Max = 65'536;

/* ──────────────────────────────────────────────────────────────── */
/* Outgoing MIDI message of any length                              */
/* ──────────────────────────────────────────────────────────────── */
struct MidiOutMessage {
    uint32_t             deviceId;
    std::vector<uint8_t> data;      // 1 … 65 536 bytes
};

#endif /* _DBM_MIDI_MESSAGES_H_ */
