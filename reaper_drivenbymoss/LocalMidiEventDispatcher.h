// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_LOCAL_MIDI_EVENT_DISPATCHER_H_
#define _DBM_LOCAL_MIDI_EVENT_DISPATCHER_H_

#include <algorithm>
#include <array>
#include <mutex>

#include "CodeAnalysis.h"

DISABLE_WARNINGS_EXTERNAL_PUSH
#include "reaper_plugin.h"
DISABLE_WARNINGS_EXTERNAL_POP


/**
 * Helper class to insert MIDI events from Java into the MIDI input streams of Reaper. Events can be added
 * from any thread. The audio thread never waits for the other threads and does not allocate memory.
 */
class LocalMidiEventDispatcher
{
public:
	// The maximum number of events which can wait to be sent to Reaper, further ones are dropped
	static constexpr size_t MAX_EVENTS = 1024;


	LocalMidiEventDispatcher() noexcept = default;
	LocalMidiEventDispatcher(const LocalMidiEventDispatcher&) = delete;
	LocalMidiEventDispatcher& operator=(const LocalMidiEventDispatcher&) = delete;
	LocalMidiEventDispatcher(LocalMidiEventDispatcher&&) = delete;
	LocalMidiEventDispatcher& operator=(LocalMidiEventDispatcher&&) = delete;
	~LocalMidiEventDispatcher() = default;


	/**
	 * Add an event. Can be called from any thread except the audio thread.
	 *
	 * @param deviceID The ID of the MIDI input to which to add the event
	 * @param status The MIDI status byte
	 * @param data1 The first MIDI data byte
	 * @param data2 The second MIDI data byte
	 * @return False if too many events are waiting, the event is dropped
	 */
	bool Push(int deviceID, unsigned char status, unsigned char data1, unsigned char data2)
	{
		const std::lock_guard<std::mutex> lock(this->producerMutex);
		if (this->pendingCount >= MAX_EVENTS)
			return false;
		DISABLE_WARNING_USE_GSL_AT
		DISABLE_WARNING_PUSH
		// The index is checked above
		DISABLE_WARNING_ACCESS_ARRAYS_WITH_CONST
		PendingEvent& event = this->pendingEvents[this->pendingCount];
		DISABLE_WARNING_POP
		event.deviceID = deviceID;
		event.message = { status, data1, data2 };
		this->pendingCount++;
		return true;
	}


	/**
	 * Take over all waiting events. Must be called from the audio thread once per audio buffer before
	 * AddEvents. If another thread is currently adding an event, nothing is taken over and the events are
	 * sent with the next audio buffer. Events of devices for which AddEvents is not called are dropped.
	 */
	void BeginAudioBuffer() noexcept
	{
		this->audioEventCount = 0;

		// Never wait on the audio thread
		if (!this->producerMutex.try_lock())
			return;
		DISABLE_WARNING_PUSH
		// Copying trivial structs does not throw
		DISABLE_WARNING_CAN_THROW
		std::copy_n(this->pendingEvents.begin(), this->pendingCount, this->audioEvents.begin());
		DISABLE_WARNING_POP
		this->audioEventCount = this->pendingCount;
		this->pendingCount = 0;
		this->producerMutex.unlock();
	}


	/**
	 * Add the events, which were taken over for a device, to its MIDI input stream. Must be called from
	 * the audio thread.
	 *
	 * @param deviceID The ID of the MIDI input
	 * @param eventList The MIDI events of the input
	 */
	void AddEvents(int deviceID, MIDI_eventlist* eventList) const noexcept
	{
		if (eventList == nullptr)
			return;

		// Do not use gsl:at for performance reasons!
		DISABLE_WARNING_USE_GSL_AT
		DISABLE_WARNING_ACCESS_ARRAYS_WITH_CONST
		for (size_t i = 0; i < this->audioEventCount; i++)
		{
			const PendingEvent& pendingEvent = this->audioEvents[i];
			if (pendingEvent.deviceID != deviceID)
				continue;

			MIDI_event_t event{};
			event.frame_offset = 0;
			event.size = 3;
			event.midi_message[0] = pendingEvent.message[0];
			event.midi_message[1] = pendingEvent.message[1];
			event.midi_message[2] = pendingEvent.message[2];
			DISABLE_WARNING_PUSH
			// Reaper SDK method, does not throw
			DISABLE_WARNING_CAN_THROW
			eventList->AddItem(&event);
			DISABLE_WARNING_POP
		}
	}


private:
	struct PendingEvent
	{
		int deviceID{ 0 };
		std::array<unsigned char, 3> message{};
	};

	// Written by the producers, protected by the mutex
	std::mutex producerMutex;
	std::array<PendingEvent, MAX_EVENTS> pendingEvents{};
	size_t pendingCount{ 0 };

	// Only accessed by the audio thread
	std::array<PendingEvent, MAX_EVENTS> audioEvents{};
	size_t audioEventCount{ 0 };
};

#endif /* _DBM_LOCAL_MIDI_EVENT_DISPATCHER_H_ */
