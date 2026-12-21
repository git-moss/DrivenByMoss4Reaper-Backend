// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_MIDI_PROCESSING_STRUCTURES_H_
#define _DBM_MIDI_PROCESSING_STRUCTURES_H_

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <numeric>
#include <set>
#include <unordered_map>
#include <vector>

#include "CodeAnalysis.h"


constexpr size_t MAX_NOTE_INPUTS = 16;


// Immutable per-note-input filter set
using FilterSet = std::vector<std::vector<unsigned char>>;


/**
 * Structure for key and velocity translation tables.
 */
struct NoteInputData
{
    // Needs to be stored for rebuilding the fast lookup table! in DeviceNoteData
    FilterSet filters;
    std::array<int, 128> keyTable{};
    std::array<int, 128> velocityTable{};

    NoteInputData() noexcept
    {
        DISABLE_WARNING_USE_GSL_AT
        DISABLE_WARNING_ACCESS_ARRAYS_WITH_CONST
        // Default is identity
        for (int i = 0; i < 128; ++i)
        {
            keyTable[i] = i;
            velocityTable[i] = i;
        }
    }
};


/**
 * Structure for note input lookup tables.
 */
struct DeviceNoteData
{
    std::array<NoteInputData, MAX_NOTE_INPUTS> noteInputs;

    // Lookup tables for RT thread: [noteInputIndex][noteNumber]
    std::array<std::array<int, 128>, MAX_NOTE_INPUTS> keyLookup;
    std::array<std::array<int, 128>, MAX_NOTE_INPUTS> velocityLookup;

    // Filter matching table for RT thread: [noteInputIndex][status][data1], true = match
    std::array<std::array<std::array<bool, 128>, 256>, MAX_NOTE_INPUTS> filterMatch{};

    // Filters which also match the 2nd data byte, these are rare: [noteInputIndex] -> list of status, data1, data2
    std::array<std::vector<std::array<unsigned char, 3>>, MAX_NOTE_INPUTS> exactFilterMatch{};


    DeviceNoteData() noexcept
    {
        this->BuildKeyLookup();
        this->BuildVelocityLookup();
        this->BuildFilterLookup();
    }


    // Copy keyTable for fast runtime access
    void BuildKeyLookup() noexcept
    {
        // Do not use gsl:at for performance reasons!
        DISABLE_WARNING_USE_GSL_AT
        DISABLE_WARNING_ACCESS_ARRAYS_WITH_CONST

        for (size_t noteIdx = 0; noteIdx < MAX_NOTE_INPUTS; ++noteIdx)
        {
            const auto& noteData = noteInputs[noteIdx];
            for (int i = 0; i < 128; ++i)
                this->keyLookup[noteIdx][i] = noteData.keyTable[i];
        }
    }


    // Copy velocityTable for fast runtime access
    void BuildVelocityLookup() noexcept
    {
        // Do not use gsl:at for performance reasons!
        DISABLE_WARNING_USE_GSL_AT
        DISABLE_WARNING_ACCESS_ARRAYS_WITH_CONST

        for (size_t noteIdx = 0; noteIdx < MAX_NOTE_INPUTS; ++noteIdx)
        {
            const auto& noteData = noteInputs[noteIdx];
            for (int i = 0; i < 128; ++i)
                this->velocityLookup[noteIdx][i] = noteData.velocityTable[i];
        }
    }


    // Build filter match table
    void BuildFilterLookup() noexcept
    {
        // Do not use gsl:at for performance reasons!
        DISABLE_WARNING_USE_GSL_AT
        DISABLE_WARNING_ACCESS_ARRAYS_WITH_CONST

        for (size_t noteIdx = 0; noteIdx < MAX_NOTE_INPUTS; ++noteIdx)
        {
            // Remove the matches of the previous filters
            for (auto& statusMatch : this->filterMatch[noteIdx])
                statusMatch = {};
            this->exactFilterMatch[noteIdx].clear();

            const auto& noteData = noteInputs[noteIdx];
            for (const auto& filter : noteData.filters)
            {
                if (filter.size() == 1)
                {
                    auto& array = this->filterMatch[noteIdx][filter[0]];
                    for (size_t i = 0; i < array.size(); i++)
                        array[i] = true;
                }
                else if (filter.size() == 2)
                {
                    if (filter[1] < 128)
                        this->filterMatch[noteIdx][filter[0]][filter[1]] = true;
                }
                else if (filter.size() == 3)
                {
                    try
                    {
                        this->exactFilterMatch[noteIdx].push_back({ filter[0], filter[1], filter[2] });
                    }
                    catch (...)
                    {
                        // Out of memory, the filter is ignored
                    }
                }
            }
        }
    }
};


/**
 * A MIDI input which is read on the audio thread together with its note input data.
 */
struct ActiveMidiInput
{
    int deviceID{ 0 };
    std::shared_ptr<const DeviceNoteData> noteData;
};

using ActiveMidiInputs = std::vector<ActiveMidiInput>;


/**
 * Manages the active MIDI inputs and their note input data. Changes are made from the Java threads, the
 * audio thread reads the data without locks and memory (de-)allocation:
 * - Each change creates a new immutable snapshot which replaces the current one via an atomic pointer.
 * - The audio thread marks the start and end of each audio buffer. Replaced snapshots are only deleted
 *   (on the thread which makes a change) when the audio thread cannot use them anymore.
 * - Only the data of the changed device is copied, the data of the other devices is shared.
 */
class MidiInputRegistry
{
public:
    MidiInputRegistry() noexcept = default;
    MidiInputRegistry(const MidiInputRegistry&) = delete;
    MidiInputRegistry& operator=(const MidiInputRegistry&) = delete;
    MidiInputRegistry(MidiInputRegistry&&) = delete;
    MidiInputRegistry& operator=(MidiInputRegistry&&) = delete;

    ~MidiInputRegistry()
    {
        DISABLE_WARNING_DONT_USE_NEW
        delete this->current.exchange(nullptr);
    }


    /**
     * Add or remove a MIDI input to/from the inputs which are read on the audio thread.
     *
     * @param deviceID The ID of the MIDI input
     * @param isActive True to add the MIDI input otherwise it is removed
     */
    void SetInputActive(int deviceID, bool isActive)
    {
        const std::lock_guard<std::mutex> lock(this->mutex);
        if (isActive)
            this->activeInputs.insert(deviceID);
        else
            this->activeInputs.erase(deviceID);
        this->Publish();
    }


    /**
     * Set the MIDI filters for a note input.
     *
     * @param deviceID The ID of the MIDI input to which the note input belongs
     * @param noteInputIndex The index of the note input, must be less than MAX_NOTE_INPUTS
     * @param filters The filters
     */
    void SetFilters(int deviceID, size_t noteInputIndex, FilterSet filters)
    {
        this->ChangeDevice(deviceID, [noteInputIndex, &filters](DeviceNoteData& deviceData) noexcept
            {
                DISABLE_WARNING_USE_GSL_AT
                deviceData.noteInputs[noteInputIndex].filters = std::move(filters);
                deviceData.BuildFilterLookup();
            });
    }


    /**
     * Set the key translation table for a note input.
     *
     * @param deviceID The ID of the MIDI input to which the note input belongs
     * @param noteInputIndex The index of the note input, must be less than MAX_NOTE_INPUTS
     * @param table The translation table
     */
    void SetKeyTable(int deviceID, size_t noteInputIndex, const std::array<int, 128>& table)
    {
        this->ChangeDevice(deviceID, [noteInputIndex, &table](DeviceNoteData& deviceData) noexcept
            {
                DISABLE_WARNING_USE_GSL_AT
                deviceData.noteInputs[noteInputIndex].keyTable = table;
                deviceData.BuildKeyLookup();
            });
    }


    /**
     * Set the velocity translation table for a note input.
     *
     * @param deviceID The ID of the MIDI input to which the note input belongs
     * @param noteInputIndex The index of the note input, must be less than MAX_NOTE_INPUTS
     * @param table The translation table
     */
    void SetVelocityTable(int deviceID, size_t noteInputIndex, const std::array<int, 128>& table)
    {
        this->ChangeDevice(deviceID, [noteInputIndex, &table](DeviceNoteData& deviceData) noexcept
            {
                DISABLE_WARNING_USE_GSL_AT
                deviceData.noteInputs[noteInputIndex].velocityTable = table;
                deviceData.BuildVelocityLookup();
            });
    }


    /**
     * Remove a MIDI input from the inputs which are read on the audio thread and remove its note input
     * data. Otherwise, the filters of note inputs, which are not created again after a restart of the
     * controller, would still be active.
     *
     * @param deviceID The ID of the MIDI input
     */
    void RemoveInput(int deviceID)
    {
        const std::lock_guard<std::mutex> lock(this->mutex);
        this->activeInputs.erase(deviceID);
        this->noteData.erase(deviceID);
        this->Publish();
    }


    /**
     * Must be called from the audio thread at the start of an audio buffer. Each call must be followed by
     * a call to EndAudioBuffer.
     *
     * @return The active MIDI inputs, which can be used until EndAudioBuffer is called, might be null
     */
    const ActiveMidiInputs* BeginAudioBuffer() noexcept
    {
        // Odd number: the audio thread might use the current snapshot
        this->audioSequence.fetch_add(1);
        return this->current.load();
    }


    /**
     * Must be called from the audio thread at the end of an audio buffer.
     */
    void EndAudioBuffer() noexcept
    {
        this->audioSequence.fetch_add(1);
    }


private:
    struct RetiredSnapshot
    {
        std::unique_ptr<const ActiveMidiInputs> snapshot;
        uint32_t audioSequence{ 0 };
    };

    // Protects all members except current and audioSequence
    std::mutex mutex;
    std::set<int> activeInputs;
    std::unordered_map<int, std::shared_ptr<const DeviceNoteData>> noteData;
    std::vector<RetiredSnapshot> retired;

    std::atomic<const ActiveMidiInputs*> current{ nullptr };
    std::atomic<uint32_t> audioSequence{ 0 };


    template<typename Change>
    void ChangeDevice(int deviceID, Change change)
    {
        const std::lock_guard<std::mutex> lock(this->mutex);
        const auto it = this->noteData.find(deviceID);
        std::shared_ptr<DeviceNoteData> updated = it == this->noteData.end() ? std::make_shared<DeviceNoteData>() : std::make_shared<DeviceNoteData>(*it->second);
        change(*updated);
        this->noteData[deviceID] = std::move(updated);
        this->Publish();
    }


    // Must be called while the mutex is locked
    void Publish()
    {
        std::unique_ptr<ActiveMidiInputs> snapshot = std::make_unique<ActiveMidiInputs>();
        for (const int deviceID : this->activeInputs)
        {
            // Inputs without note input data are not read
            const auto it = this->noteData.find(deviceID);
            if (it != this->noteData.end())
                snapshot->push_back({ deviceID, it->second });
        }

        std::unique_ptr<const ActiveMidiInputs> previous{ this->current.exchange(snapshot.release()) };
        if (previous)
            this->retired.push_back({ std::move(previous), this->audioSequence.load() });

        // Delete the snapshots which the audio thread cannot use anymore: it was not inside of an audio buffer
        // when the snapshot was replaced or it has finished that audio buffer
        const uint32_t sequence = this->audioSequence.load();
        this->retired.erase(std::remove_if(this->retired.begin(), this->retired.end(), [sequence](const RetiredSnapshot& retiredSnapshot) noexcept
            {
                return (retiredSnapshot.audioSequence & 1) == 0 || retiredSnapshot.audioSequence != sequence;
            }), this->retired.end());
    }
};


#endif /* _DBM_MIDI_PROCESSING_STRUCTURES_H_ */
