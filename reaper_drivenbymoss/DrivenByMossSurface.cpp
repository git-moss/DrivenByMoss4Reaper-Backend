// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <thread>

#include "ReaDebug.h"
#include "DrivenByMossSurface.h"

// Singleton, deleted from Reaper
std::atomic<DrivenByMossSurface*> surfaceInstance{ nullptr };

// The number of currently active accesses to the surface
std::atomic<int> SurfaceAccess::users{ 0 };


/**
 * Wait until no thread uses the surface anymore. The surface must already be removed from the global
 * variable.
 */
void SurfaceAccess::WaitUntilUnused() noexcept
{
	while (users.load() > 0)
		std::this_thread::yield();
}


/**
 * Constructor.
 */
DISABLE_WARNING_NO_REF_TO_UNIQUE_PTR
DrivenByMossSurface::DrivenByMossSurface(std::unique_ptr<JavaBackend>& aJvmManager, midi_Output* (*aGetMidiOutput)(int idx)) : jvmManager(aJvmManager), GetMidiOutput(aGetMidiOutput), model(functionExecutor)
{
	ReaDebug::setModel(&model);
}


/**
 * Destructor. Note: delete is called from Reaper on shutdown, no need to do it ourselves!
 */
DrivenByMossSurface::~DrivenByMossSurface()
{
	// Null global variables but only if there is not already a new surface
	DrivenByMossSurface* expected = this;
	if (surfaceInstance.compare_exchange_strong(expected, nullptr))
		ReaDebug::setModel(nullptr);

	// The audio and Java threads might still use this surface
	SurfaceAccess::WaitUntilUnused();

	// Do not destroy the JVM if this is not a real shutdown (= when triggered from closing the configuration dialog)
	if (this->isShutdown)
	{
		if (jvmManager)
			jvmManager.reset();
	}
}


void DrivenByMossSurface::Shutdown()
{
	this->isShutdown = true;

	try
	{
		// Send final cleanup
		if (jvmManager)
			jvmManager->ShutdownControllers();

		this->SendMIDIEventsToOutputs();
	}
	catch (...)
	{
		ReaDebug() << "Could not update device.";
	}
}


const char* DrivenByMossSurface::GetTypeString() noexcept
{
	return "DrivenByMoss4Reaper";
}


const char* DrivenByMossSurface::GetDescString() noexcept
{
	return "DrivenByMoss4Reaper - Supports lot's of surfaces...";
}


const char* DrivenByMossSurface::GetConfigString() noexcept
{
	// String must not be empty or otherwise the surface is not instantiated on startup
	return "empty";
}


/**
 * The control surface callback function for updating the device. Called 30x/sec or so.
 */
void DrivenByMossSurface::Run()
{
	if (this->jvmManager == nullptr || this->isShutdown)
		return;

	// The infrastructure must be started again if the Java process was restarted
	if (this->jvmManager->CheckConnection())
	{
		this->isInfrastructureUp = false;
		this->isAudioClosedReported = false;
	}

	if (!this->jvmManager->IsRunning())
		return;

	// Infrastructure needs to startup here to ensure that the Reaper audio layer is up 
	// and running otherwise there might be a deadlock on Macos
	if (!this->isInfrastructureUp)
	{
		if (Audio_IsRunning() == 0)
		{
			// Tell Java once why it cannot start yet, it shows a message in its window
			if (!this->isAudioClosedReported)
			{
				this->jvmManager->UpdateModel("/project/engine 0\n");
				this->isAudioClosedReported = true;
			}
			return;
		}
		const std::lock_guard<std::mutex> lock(this->startInfrastructureMutex);
		if (!this->isInfrastructureUp)
		{
			this->jvmManager->StartInfrastructure();
			this->isInfrastructureUp = true;
		}
	}

	try
	{
		if (!this->jvmManager->IsFetchingMIDI())
			this->FetchIncomingMidi([this](int deviceID, const unsigned char* data, int size) { this->jvmManager->OnMIDIEvent(deviceID, data, size); });
		this->SendMIDIEventsToOutputs();
		this->functionExecutor.ExecuteFunctions();
	}
	catch (const std::exception& ex)
	{
		ReaDebug() << "Could not update device: " << ex.what();
	}
	catch (...)
	{
		ReaDebug() << "Could not update device.";
	}

	this->oscParser.GetActionProcessor().CheckActionSelection();

	// Only update each 2nd call (about 60ms)
	this->updateModel = !this->updateModel;
	if (!this->updateModel)
		return;

	try
	{
		const std::string data = this->CollectData(this->model.ShouldDump());
		if (data.length() > 0)
			this->jvmManager->UpdateModel(data);
		this->hasCollectError = false;
	}
	catch (const std::exception& ex)
	{
		this->HandleCollectError(ex.what());
	}
	catch (...)
	{
		this->HandleCollectError("Unknown error.");
	}
}


/**
 * Handle an error which happened while collecting the data.
 *
 * @param message The error message
 */
void DrivenByMossSurface::HandleCollectError(const char* message)
{
	// The already collected changes are lost, therefore send all data with the next update
	this->model.SetDump();

	// Do not flood the console if the error happens on each update
	if (this->hasCollectError)
		return;
	this->hasCollectError = true;
	ReaDebug() << "Could not collect data: " << message;
}


void DrivenByMossSurface::SetTrackListChange() noexcept
{
	// Not used
}

void DrivenByMossSurface::SetSurfaceVolume(MediaTrack* trackid, double volume) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetSurfacePan(MediaTrack* trackid, double pan) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetSurfaceMute(MediaTrack* trackid, bool mute) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetSurfaceSelected(MediaTrack* trackid, bool selected) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetSurfaceSolo(MediaTrack* trackid, bool solo) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetSurfaceRecArm(MediaTrack* trackid, bool recarm) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetPlayState(bool play, bool pause, bool rec) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetRepeatState(bool rep) noexcept
{
	// Not used
}

void DrivenByMossSurface::SetTrackTitle(MediaTrack* trackid, const char* title) noexcept
{
	// Not used
}

bool DrivenByMossSurface::GetTouchState(MediaTrack* trackid, int isPan)
{
	if (trackid == GetMasterTrack(ReaperUtils::GetProject()))
		return isPan ? model.isMasterPanTouch : model.isMasterVolumeTouch;

	const int position = static_cast<int>(GetMediaTrackInfo_Value(trackid, "IP_TRACKNUMBER")) - 1;
	if (position < 0)
		return false;

	const std::unique_ptr<Track>& trackPtr = model.GetTrack(position);
	return isPan ? trackPtr->isPanTouch : trackPtr->isVolumeTouch;
}

void DrivenByMossSurface::SetAutoMode(int mode) noexcept
{
	// Not used
}


void DrivenByMossSurface::ResetCachedVolPanStates() noexcept
{
	// Not used
}


void DrivenByMossSurface::OnTrackSelection(MediaTrack* trackid) noexcept
{
	// Not used
}


void DrivenByMossSurface::FetchIncomingMidi(const std::function<void(int, const unsigned char*, int)>& handler)
{
	if (this->isShutdown)
		return;

	this->incomingMidi.PopAll([&handler](uint32_t deviceID, const uint8_t* data, uint32_t size)
		{
			handler(gsl::narrow_cast<int>(deviceID), data, gsl::narrow_cast<int>(size));
		});

	const uint32_t dropped = this->incomingMidi.TakeDroppedCount();
	if (dropped > 0)
		ReaDebug() << "Dropped " << static_cast<int>(dropped) << " incoming MIDI message(s) since they could not be processed fast enough.";
}


void DrivenByMossSurface::SendMIDIEventsToOutputs()
{
	std::vector<MidiOutMessage> messages;
	{
		const std::lock_guard<std::mutex> lock(this->outgoingMidiMutex);
		messages.swap(this->outgoingMidi);
	}

	for (const MidiOutMessage& message : messages)
	{
		const std::vector<uint8_t>& data = message.data;
		const size_t size = data.size();
		if (size > 3)
			HandleSysex(message.deviceId, data.data(), gsl::narrow_cast<uint32_t>(size));
		else if (size > 0)
			HandleShortMidi(message.deviceId, data.at(0), size > 1 ? data.at(1) : 0, size > 2 ? data.at(2) : 0);
	}
}


void DrivenByMossSurface::HandleShortMidi(uint32_t deviceId, uint8_t status, uint8_t data1, uint8_t data2)
{
	midi_Output* midiout = GetMidiOutput(deviceId);
	if (midiout == nullptr)
		return;

	MIDI_event_t event{};
	event.frame_offset = 0;
	event.size = 3;
	event.midi_message[0] = status;
	event.midi_message[1] = data1;
	event.midi_message[2] = data2;
	midiout->SendMsg(&event, -1);
}


void DrivenByMossSurface::HandleSysex(uint32_t deviceId, const uint8_t* data, uint32_t size)
{
	midi_Output* midiout = GetMidiOutput(deviceId);
	if (midiout == nullptr)
		return;

	// Dynamically allocate memory for the MIDI_event_t and the data
	// Subtract 4 because MIDI_event_t already includes the first 4 bytes
	size_t eventSize = sizeof(MIDI_event_t);
	if (size > 4)
	{
		eventSize += size;
		eventSize -= 4;
	}

	std::vector<std::uint8_t> buffer(eventSize);
	// Cannot avoid this
	DISABLE_WARNING_REINTERPRET_CAST
	auto* evt = reinterpret_cast<MIDI_event_t*>(buffer.data());

	evt->frame_offset = 0;
	evt->size = size;
	// Both have to be like this to fulfil the C API
	DISABLE_WARNING_ARRAY_POINTER_DECAY
	DISABLE_WARNING_BUFFER_OVERFLOW
	std::memcpy(evt->midi_message, data, size);

	midiout->SendMsg(evt, -1);
}