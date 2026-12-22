// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <cmath>
#include <cstring>
#include <sstream>

#include "CodeAnalysis.h"
#include "TrackProcessor.h"
#include "OscProcessor.h"
#include "ReaperUtils.h"
#include "ReaDebug.h"
#include "StringUtils.h"
#include "DrivenByMossSurface.h"


/**
 * Constructor.
 *
 * @param aModel The model to share data
 */
TrackProcessor::TrackProcessor(Model& aModel) : OscProcessor(aModel)
{
	// Intentionally empty
}


/** {@inheritDoc} */
void TrackProcessor::Process(std::deque<std::string>& path) noexcept
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	const char* cmd = SafeGet(path, 1);

	// These do not use the given track index since the pinned track might have already been moved
	if (std::strcmp(cmd, "movePinnedPrev") == 0)
	{
		MovePinnedTrack(project, false);
		return;
	}

	if (std::strcmp(cmd, "movePinnedNext") == 0)
	{
		MovePinnedTrack(project, true);
		return;
	}

	const char* param = SafeGet(path, 0);
	const int dawIndex = atoi(param);
	int trackIndex = GetTrackIndex(project, dawIndex);
	MediaTrack* track = GetTrack(project, trackIndex);
	if (!track)
		return;

	if (std::strcmp(cmd, "scrollto") == 0)
	{
		SetOnlyTrackSelected(track);
		ScrollTrackIntoView(track);
		this->model.FollowDeviceTrack(project);
		return;
	}

	if (std::strcmp(cmd, "remove") == 0)
	{
		PreventUIRefresh(1);
		Undo_BeginBlock2(project);
		DeleteTrack(track);
		// Make sure that a track is selected
		if (GetSelectedTrack2(project, 0, true) == nullptr)
		{
			if (trackIndex >= CountTracks(project))
				trackIndex = trackIndex - 1;
			if (trackIndex >= 0)
			{
				track = GetTrack(project, trackIndex);
				if (track)
					SetTrackSelected(track, true);
			}
		}
		UpdateArrange();
		Undo_EndBlock2(project, "Delete track", UNDO_STATE_ALL);
		PreventUIRefresh(-1);
		return;
	}

	if (std::strcmp(cmd, "movePrev") == 0)
	{
		if (trackIndex > 0)
		{
			PreventUIRefresh(1);
			Undo_BeginBlock2(project);
			ReorderSelectedTracks(trackIndex - 1, 0);
			UpdateArrange();
			Undo_EndBlock2(project, "Move track", UNDO_STATE_ALL);
			PreventUIRefresh(-1);
		}
		return;
	}

	if (std::strcmp(cmd, "moveNext") == 0)
	{
		//if (trackIndex + 2 < CountTracks(project))
		//{
		PreventUIRefresh(1);
		Undo_BeginBlock2(project);
		ReorderSelectedTracks(trackIndex + 2, 0);
		UpdateArrange();
		Undo_EndBlock2(project, "Move track", UNDO_STATE_ALL);
		PreventUIRefresh(-1);
		//		}
		return;
	}

	if (std::strcmp(cmd, "addEqualizer") == 0)
	{
		AddEqualizer(project, track);
		return;
	}

	// Note: Currently not used and not tested...
	if (std::strcmp(cmd, "clearAutomation") == 0)
	{
		this->DeleteAllAutomationEnvelopes(project, track);
		return;
	}

	if (std::strcmp(cmd, "recordClip") == 0)
	{
		RecordMidiClip(project, track);
		return;
	}

	if (std::strcmp(cmd, "clip") == 0)
	{
		if (path.size() < 4)
			return;
		const int clipIndex = atoi(SafeGet(path, 2));
		MediaItem* item = this->GetClip(track, clipIndex);
		if (item == nullptr)
			return;

		const char* subcmd = SafeGet(path, 3);

		if (std::strcmp(subcmd, "select") == 0)
		{
			Main_OnCommandEx(UNSELECT_ALL_ITEMS, 0, project);
			SetMediaItemSelected(item, true);
			UpdateTimeline();
			return;
		}

		if (std::strcmp(subcmd, "launch") == 0)
		{
			const double position = GetMediaItemInfo_Value(item, "D_POSITION");
			SetEditCurPos2(project, position, true, true);
			if ((GetPlayStateEx(project) & 1) == 0)
				CSurf_OnPlay();
			return;
		}

		if (std::strcmp(subcmd, "record") == 0)
		{
			const double position = GetMediaItemInfo_Value(item, "D_POSITION");
			SetEditCurPos2(project, position, true, true);
			if ((GetPlayStateEx(project) & 4) == 0)
				CSurf_OnRecord();
			return;
		}

		if (std::strcmp(subcmd, "remove") == 0)
		{
			DeleteTrackMediaItem(track, item);
			UpdateTimeline();
			Undo_OnStateChangeEx("Delete item", UNDO_STATE_ITEMS, -1);
			return;
		}

		if (std::strcmp(subcmd, "duplicate") == 0)
		{
			Main_OnCommandEx(UNSELECT_ALL_ITEMS, 0, project);
			SetMediaItemSelected(item, true);
			Main_OnCommandEx(DUPLICATE_ITEMS, 0, project);
			UpdateTimeline();
			Undo_OnStateChangeEx("Duplicate item", UNDO_STATE_ITEMS, -1);
			return;
		}

		return;
	}
}


/** {@inheritDoc} */
void TrackProcessor::Process(std::deque<std::string>& path, int value)
{
	if (path.empty())
		return;

	const char* cmd = SafeGet(path, 1);

	// Must also work if there is no selected track (to be able to un-pin)
	if (std::strcmp(cmd, "pin") == 0)
	{
		this->model.pinnedTrackIndex = value;
		return;
	}

	ReaProject* project = ReaperUtils::GetProject();
	const int trackIndex = GetTrackIndex(project, atoi(SafeGet(path, 0)));
	if (trackIndex < 0)
		return;
	MediaTrack* track = GetTrack(project, trackIndex);
	if (!track)
		return;

	if (std::strcmp(cmd, "select") == 0)
	{
		SetOnlyTrackSelected(track);
		ScrollTrackIntoView(track);
		this->model.FollowDeviceTrack(project);
		return;
	}

	if (std::strcmp(cmd, "toggleMultiSelect") == 0)
	{
		const bool isSelected = !IsTrackSelected(track);
		SetTrackSelected(track, isSelected);
		if (isSelected)
			ScrollTrackIntoView(track);
		this->model.FollowDeviceTrack(project);
		return;
	}

	if (std::strcmp(cmd, "isGroupExpanded") == 0)
	{
		int folderCompact = value > 0 ? 0 : 2;
		GetSetMediaTrackInfo(track, "I_FOLDERCOMPACT", &folderCompact);
		return;
	}

	if (std::strcmp(cmd, "createClip") == 0)
	{
		CreateMidiClip(project, track, value, false);
		return;
	}

	if (std::strcmp(cmd, "createClipAndRecord") == 0)
	{
		CreateMidiClip(project, track, value, true);
		return;
	}

	if (std::strcmp(cmd, "active") == 0)
	{
		SetIsActivated(project, track, value > 0);
		return;
	}

	if (std::strcmp(cmd, "solo") == 0)
	{
		Undo_BeginBlock2(project);
		SetTrackUISolo(track, value, IGNORE_GROUP_FLAGS);
		Undo_EndBlock2(project, "Toggle track solo", UNDO_STATE_ALL);
		return;
	}

	if (std::strcmp(cmd, "mute") == 0)
	{
		Undo_BeginBlock2(project);
		SetTrackUIMute(track, value, IGNORE_GROUP_FLAGS);
		// Reaper ignores the change if the track is locked, always send back the current state
		this->model.GetTrack(trackIndex)->mute = -1;
		Undo_EndBlock2(project, "Toggle track mute", UNDO_STATE_ALL);
		return;
	}

	if (std::strcmp(cmd, "recarm") == 0)
	{
		Undo_BeginBlock2(project);
		SetTrackUIRecArm(track, value, IGNORE_GROUP_FLAGS);
		Undo_EndBlock2(project, "Toggle track record arming", UNDO_STATE_ALL);
		return;
	}

	if (std::strcmp(cmd, "monitor") == 0)
	{
		Undo_BeginBlock2(project);
		SetTrackUIInputMonitor(track, value > 0 ? 1 : 0, IGNORE_GROUP_FLAGS);
		Undo_EndBlock2(project, "Toggle track recording monitor", UNDO_STATE_ALL);
		return;
	}

	if (std::strcmp(cmd, "autoMonitor") == 0)
	{
		Undo_BeginBlock2(project);
		SetTrackUIInputMonitor(track, value > 0 ? 2 : 0, IGNORE_GROUP_FLAGS);
		Undo_EndBlock2(project, "Toggle track recording monitor", UNDO_STATE_ALL);
		return;
	}

	if (std::strcmp(cmd, "overdub") == 0)
	{
		Undo_BeginBlock2(project);
		SetMediaTrackInfo_Value(track, "I_RECMODE", value > 0 ? 7 : 8);
		Undo_EndBlock2(project, "Toggle track recording parameters", UNDO_STATE_ALL);
		return;
	}

	Process(path, static_cast<double>(value));
}


/** {@inheritDoc} */
void TrackProcessor::Process(std::deque<std::string>& path, double value)
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	const int trackIndex = GetTrackIndex(project, atoi(SafeGet(path, 0)));
	if (trackIndex < 0)
		return;
	MediaTrack* track = GetTrack(project, trackIndex);
	if (!track)
		return;

	const std::unique_ptr<Track>& trackData = this->model.GetTrack(trackIndex);
	const char* cmd = SafeGet(path, 1);

	if (std::strcmp(cmd, "volume") == 0)
	{
		if (path.size() == 2)
		{
			trackData->volume = ReaperUtils::DBToValue(SLIDER2DB(value * 1000.0));
			const double newVolume = CSurf_OnVolumeChange(track, trackData->volume, false);
			CSurf_SetSurfaceVolume(track, newVolume, surfaceInstance);
			return;
		}

		const char* touchCmd = SafeGet(path, 2);
		if (std::strcmp(touchCmd, "touch") == 0)
			trackData->isVolumeTouch = value > 0;
		return;
	}

	if (std::strcmp(cmd, "pan") == 0)
	{
		if (path.size() == 2)
		{
			trackData->pan = value * 2 - 1;
			const double newPan = CSurf_OnPanChange(track, trackData->pan, false);
			CSurf_SetSurfacePan(track, newPan, nullptr);
			return;
		}

		const char* touchCmd = SafeGet(path, 2);
		if (std::strcmp(touchCmd, "touch") == 0)
			trackData->isPanTouch = value > 0;
		return;
	}

	if (std::strcmp(cmd, "send") == 0)
	{
		const int sendIndex = atoi(SafeGet(path, 2));
		const char* subcmd = SafeGet(path, 3);
		if (std::strcmp(subcmd, "volume") == 0)
		{
			DISABLE_WARNING_DANGLING_POINTER
				const std::unique_ptr<Send>& send = trackData->GetSend(sendIndex);
			send->volume = ReaperUtils::DBToValue(SLIDER2DB(value * 1000.0));
			// Hardware outputs are indexed before the sends
			CSurf_OnSendVolumeChange(track, GetTrackNumSends(track, 1) + sendIndex, send->volume, false);
			return;
		}
		if (std::strcmp(subcmd, "active") == 0)
		{
			// Hardware outputs are indexed before the sends
			ToggleTrackSendUIMute(track, GetTrackNumSends(track, 1) + sendIndex);
			return;
		}
		// The knob was released
		if (std::strcmp(subcmd, "touch") == 0 && value <= 0)
		{
			// Hardware outputs are indexed before the sends
			const int sendUIIndex = GetTrackNumSends(track, 1) + sendIndex;
			double sendVolume{ 0 };
			double sendPan{ 0 };
			// 1 = end of edit
			if (GetTrackSendUIVolPan(track, sendUIIndex, &sendVolume, &sendPan))
				SetTrackSendUIVol(track, sendUIIndex, sendVolume, 1);
		}
		return;
	}

	if (std::strcmp(cmd, "inQuantResolution") == 0)
	{
		if (value >= 0 && value <= 1)
			SetInputQuantization(project, track, value);
		return;
	}

	// Parse track fx parameter value
	if (std::strcmp(cmd, "param") == 0)
	{
		if (path.empty())
			return;
		const int fxParamNo = atoi(SafeGet(path, 2));
		int fxindexOut;
		int parmidxOut;
		if (!GetTCPFXParm(project, track, fxParamNo, &fxindexOut, &parmidxOut))
			return;
		if (std::strcmp(SafeGet(path, 3), "value") == 0)
			Parameter::SetValue(track, fxindexOut, parmidxOut, value);
		// The knob was released
		else if (std::strcmp(SafeGet(path, 3), "touch") == 0 && value <= 0)
			TrackFX_EndParamEdit(track, fxindexOut, parmidxOut);
		return;
	}
}


void TrackProcessor::Process(std::deque<std::string>& path, const std::string& value) noexcept
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	const char* param = SafeGet(path, 0);
	const int dawIndex = atoi(param);
	const int trackIndex = GetTrackIndex(project, dawIndex);
	if (trackIndex < 0)
		return;
	MediaTrack* track = GetTrack(project, trackIndex);
	if (!track)
		return;

	const char* cmd = SafeGet(path, 1);
	if (std::strcmp(cmd, "color") == 0)
	{
		SetColorOfTrack(project, track, value);
		return;
	}

	if (std::strcmp(cmd, "addDevice") == 0)
	{
		AddDevice(project, track, value);
		return;
	}

	if (std::strcmp(cmd, "name") == 0)
	{
		try
		{
			std::string val = value;

			Undo_BeginBlock2(project);
			DISABLE_WARNING_USE_GSL_AT
			GetSetMediaTrackInfo(track, "P_NAME", &val[0]);
			Undo_EndBlock2(project, "Set track name", UNDO_STATE_ALL);
		}
		catch (...)
		{
			// Can't do anything about it...
			return;
		}

		return;
	}

	if (std::strcmp(cmd, "clip") == 0)
	{
		if (path.size() < 4)
			return;
		const int clipIndex = atoi(SafeGet(path, 2));
		MediaItem* item = this->GetClip(track, clipIndex);
		if (item == nullptr)
			return;

		const char* subcmd = SafeGet(path, 3);

		if (std::strcmp(subcmd, "insertFile") == 0)
		{
			SetMediaItemSelected(item, true);
			InsertMedia(value.c_str(), 3);
			return;
		}

		return;
	}
}


void TrackProcessor::Process(std::deque<std::string>& path, const std::vector<std::string>& values)
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();

	const char* cmd = SafeGet(path, 0);

	if (std::strcmp(cmd, "addTrack") == 0)
	{
		PreventUIRefresh(1);
		Undo_BeginBlock2(project);

		// Add track
		MediaTrack* track = GetSelectedTrack(project, 0);
		const int trackID = std::max(0, std::min(GetNumTracks(), track == nullptr ? 0 : CSurf_TrackToID(track, false)));
		InsertTrackAtIndex(trackID, true);
		track = GetTrack(project, trackID);
		if (track != nullptr)
		{
			// Select the track and make it visible
			SetOnlyTrackSelected(track);
			ScrollTrackIntoView(track);

			// First parameter is the type
			const char* type = values.at(0).c_str();
			const bool isInstrument = std::strcmp(type, "INSTRUMENT") == 0;

			// Second parameter is the name, if empty generate one
			std::string name = values.at(1);
			if (name.length() == 0)
			{
				if (isInstrument)
					name = "Instrument ";
				else if (std::strcmp(type, "AUDIO") == 0)
					name = "Audio ";
				else
					name = "Effect ";
				name = MakeString() << name << trackID + 1;
			}

			// Give it a name
			GetSetMediaTrackInfo_String(track, "P_NAME", &name.front(), true);

			if (isInstrument)
			{
				// Set recording input to all MIDI inputs
				SetMediaTrackInfo_Value(track, "I_RECINPUT", 4096 | (63 << 5));
				// Activate MIDI overdub
				SetMediaTrackInfo_Value(track, "I_RECMODE", 7);
			}

			// Set the color if present
			if (strlen(values.at(2).c_str()) > 0)
			{
				// Do not return on an error, otherwise the undo block is not closed
				try
				{
					std::cmatch result;
					if (std::regex_search(values.at(2).c_str(), result, colorPattern))
					{
						const int red = std::atoi(result.str(1).c_str());
						const int green = std::atoi(result.str(2).c_str());
						const int blue = std::atoi(result.str(3).c_str());
						SetTrackColor(track, ColorToNative(red, green, blue));
					}
				}
				catch (...)
				{
					ReaDebug() << "Could not set the color of the new track.";
				}
			}

			// Add devices, if any
			for (size_t i = 3; i < values.size(); i++)
			{
				const char* deviceName = values.at(i).c_str();
				const int position = TrackFX_AddByName(track, deviceName, false, -1);
				const int newPosition = gsl::narrow_cast<int> (i) - 3;
				if (position >= 0 && position != newPosition)
					TrackFX_CopyToTrack(track, position, track, newPosition, true);
			}
		}

		Undo_EndBlock2(project, "Add track", UNDO_STATE_ALL);
		PreventUIRefresh(-1);
		return;
	}
}


void TrackProcessor::CreateMidiClip(ReaProject* project, MediaTrack* track, int beats, bool record) noexcept
{
	Undo_BeginBlock2(project);

	// Stop playback to update the play cursor position
	Main_OnCommandEx(TRANSPORT_STOP, 0, project);

	// Disable recording on all tracks
	for (int idx = 0; idx < CountTracks(project); idx++)
		SetMediaTrackInfo_Value(GetTrack(project, idx), "I_RECARM", 0);
	// Set recording mode to midi overdub
	SetMediaTrackInfo_Value(track, "I_RECMODE", 7);
	// Enable Recording on current track, if not already enabled via auto record arm
	if (!gsl::narrow_cast<bool> (GetMediaTrackInfo_Value(track, "B_AUTO_RECARM")))
		SetMediaTrackInfo_Value(track, "I_RECARM", 1);

	// Enable Loop
	GetSetRepeatEx(project, 1);

	// Remove all current selections
	SelectAllMediaItems(project, false);

	// Create a new midi clip on the given track
	double cursorPos = GetCursorPositionEx(project);
	// Respects tempo changes
	double end = TimeMap2_QNToTime(project, TimeMap2_timeToQN(project, cursorPos) + beats);

	MediaItem* item = CreateNewMIDIItemInProj(track, cursorPos, end, nullptr);
	if (item != nullptr)
	{
		// Set the loop to the item
		GetSet_LoopTimeRange(true, true, &cursorPos, &end, false);
		SetMediaItemSelected(item, true);

		// Start recording directly instead of switching from playback to recording
		Main_OnCommandEx(record ? TRANSPORT_RECORD : TRANSPORT_PLAY, 0, project);
	}

	Undo_EndBlock2(project, record ? "Create Midi Clip and Record" : "Create Midi Clip", UNDO_STATE_ALL);
}


void TrackProcessor::RecordMidiClip(ReaProject* project, MediaTrack* track) noexcept
{
	Undo_BeginBlock2(project);

	// Stop playback to update the play cursor position
	Main_OnCommandEx(TRANSPORT_STOP, 0, project);

	// Disable recording on all tracks
	for (int idx = 0; idx < CountTracks(project); idx++)
		SetMediaTrackInfo_Value(GetTrack(project, idx), "I_RECARM", 0);
	// Set recording mode to midi overdub
	SetMediaTrackInfo_Value(track, "I_RECMODE", 7);
	// Enable Recording on current track
	SetMediaTrackInfo_Value(track, "I_RECARM", 1);

	Main_OnCommandEx(TRANSPORT_RECORD, 0, project);

	Undo_EndBlock2(project, "Record Midi Clip", UNDO_STATE_ALL);
}


void TrackProcessor::SetColorOfTrack(ReaProject* project, MediaTrack* track, const std::string& value) noexcept
{
	if (track == nullptr)
		return;

	int red{ 0 };
	int green{ 0 };
	int blue{ 0 };
	try
	{
		std::cmatch result;
		if (!std::regex_search(value.c_str(), result, colorPattern))
			return;
		red = std::atoi(result.str(1).c_str());
		green = std::atoi(result.str(2).c_str());
		blue = std::atoi(result.str(3).c_str());
	}
	catch (...)
	{
		return;
	}

	Undo_BeginBlock2(project);
	SetTrackColor(track, ColorToNative(red, green, blue));
	Undo_EndBlock2(project, "Set track color", UNDO_STATE_ALL);
}


void TrackProcessor::SetIsActivated(ReaProject* project, MediaTrack* track, bool enable) noexcept
{
	Undo_BeginBlock2(project);
	if (enable)
	{
		ExecuteActionsOnTrack(project, track, { UNLOCK_TRACK_CONTROLS, SET_ALL_FX_ONLINE, UNMUTE_TRACKS });
		Track::SetExtendedState(track, Track::EXT_INACTIVE, "");
		Undo_EndBlock2(project, "Enable track", UNDO_STATE_ALL);
	}
	else
	{
		ExecuteActionsOnTrack(project, track, { MUTE_TRACKS, SET_ALL_FX_OFFLINE, LOCK_TRACK_CONTROLS });
		Track::SetExtendedState(track, Track::EXT_INACTIVE, "1");
		Undo_EndBlock2(project, "Disable track", UNDO_STATE_ALL);
	}
}


/**
 * Set the MIDI input quantization of a track.
 *
 * @param project The Reaper project
 * @param track The track
 * @param resolution The resolution in quarter notes, 0 to turn it off
 */
void TrackProcessor::SetInputQuantization(ReaProject* project, MediaTrack* track, double resolution) noexcept
{
	Undo_BeginBlock2(project);
	if (ReaperUtils::areEqual(resolution, 0))
		ExecuteActionsOnTrack(project, track, { DISABLE_MIDI_INPUT_QUANTIZE });
	else if (ReaperUtils::areEqual(resolution, 1))
		ExecuteActionsOnTrack(project, track, { ENABLE_MIDI_INPUT_QUANTIZE, SET_MIDI_INPUT_QUANTIZE_1_4 });
	else if (ReaperUtils::areEqual(resolution, 0.5))
		ExecuteActionsOnTrack(project, track, { ENABLE_MIDI_INPUT_QUANTIZE, SET_MIDI_INPUT_QUANTIZE_1_8 });
	else if (ReaperUtils::areEqual(resolution, 0.25))
		ExecuteActionsOnTrack(project, track, { ENABLE_MIDI_INPUT_QUANTIZE, SET_MIDI_INPUT_QUANTIZE_1_16 });
	else if (ReaperUtils::areEqual(resolution, 0.125))
		ExecuteActionsOnTrack(project, track, { ENABLE_MIDI_INPUT_QUANTIZE, SET_MIDI_INPUT_QUANTIZE_1_32 });
	else
		ExecuteActionsOnTrack(project, track, { ENABLE_MIDI_INPUT_QUANTIZE });
	try
	{
		// Stored in 1/1000 of a quarter note to be independent of the decimal separator of the system
		Track::SetExtendedState(track, Track::EXT_INPUT_QUANTIZATION, std::to_string(static_cast<int>(std::lround(resolution * 1000.0))));
	}
	catch (...)
	{
		// Out of memory, only the displayed value is wrong
	}
	Undo_EndBlock2(project, "Set track input quantization", UNDO_STATE_ALL);
}


/**
 * Move the pinned track by one position. The selection is not changed and the track stays pinned.
 *
 * @param project The Reaper project
 * @param moveNext True to move the track to the next position otherwise to the previous one
 */
void TrackProcessor::MovePinnedTrack(ReaProject* project, bool moveNext) noexcept
{
	const int trackIndex = GetTrackIndex(project, this->model.pinnedTrackIndex);
	if (trackIndex < 0 || (trackIndex == 0 && !moveNext))
		return;
	MediaTrack* track = GetTrack(project, trackIndex);
	if (track == nullptr)
		return;

	Undo_BeginBlock2(project);
	ExecuteOnTrack(project, track, [trackIndex, moveNext]() noexcept
		{
			ReorderSelectedTracks(moveNext ? trackIndex + 2 : trackIndex - 1, 0);
		});
	UpdateArrange();
	Undo_EndBlock2(project, "Move track", UNDO_STATE_ALL);

	this->model.pinnedTrackIndex = ReaperUtils::GetVisibleTrackIndex(project, track);
}


/**
 * Execute actions, which work on the selected tracks, only on the given track.
 *
 * @param project The Reaper project
 * @param track The track
 * @param actions The IDs of the actions to execute
 */
void TrackProcessor::ExecuteActionsOnTrack(ReaProject* project, MediaTrack* track, std::initializer_list<int> actions) noexcept
{
	ExecuteOnTrack(project, track, [project, actions]() noexcept
		{
			for (const int action : actions)
				Main_OnCommandEx(action, 0, project);
		});
}


/**
 * Execute a function, which works on the selected tracks, only on the given track. The current track
 * selection is restored afterwards.
 *
 * @param project The Reaper project
 * @param track The track
 * @param f The function (noexcept) to execute
 */
template<typename F>
void TrackProcessor::ExecuteOnTrack(ReaProject* project, MediaTrack* track, F&& f) noexcept
{
	std::vector<MediaTrack*> selectedTracks;
	try
	{
		const int count = CountSelectedTracks2(project, true);
		selectedTracks.reserve(count);
		for (int i = 0; i < count; i++)
			selectedTracks.push_back(GetSelectedTrack2(project, i, true));
	}
	catch (...)
	{
		return;
	}

	PreventUIRefresh(1);

	SetOnlyTrackSelected(track);
	f();

	SetTrackSelected(track, false);
	for (MediaTrack* selectedTrack : selectedTracks)
		SetTrackSelected(selectedTrack, true);

	PreventUIRefresh(-1);
}


int TrackProcessor::GetTrackIndex(ReaProject* project, int dawTrackIndex) const noexcept
{
	return ReaperUtils::GetTrackIndex(project, dawTrackIndex);
}


/**
 * Get a clip of a track. Items without an active take (e.g. empty items) are not counted since they are
 * also not sent as clips, see DataCollector::CollectSessionData.
 *
 * @param track The track
 * @param clipIndex The index of the clip
 * @return The media item or null if it does not exist
 */
MediaItem* TrackProcessor::GetClip(MediaTrack* track, int clipIndex) const noexcept
{
	if (clipIndex < 0)
		return nullptr;

	int index{ 0 };
	const int count = CountTrackMediaItems(track);
	for (int i = 0; i < count; i++)
	{
		MediaItem* item = GetTrackMediaItem(track, i);
		if (item == nullptr || GetActiveTake(item) == nullptr)
			continue;
		if (index == clipIndex)
			return item;
		index++;
	}
	return nullptr;
}


void TrackProcessor::DeleteAllAutomationEnvelopes(ReaProject* project, MediaTrack* track) noexcept
{
	PreventUIRefresh(1);
	Undo_BeginBlock2(project);

	const double end = GetProjectLength(project);

	const int count = CountTrackEnvelopes(track);
	for (int i = 0; i < count; i++)
	{
		TrackEnvelope* envelope = GetTrackEnvelope(track, i);
		DeleteEnvelopePointRange(envelope, 0, end);
	}

	Undo_EndBlock2(project, "Delete all automation envelopes of track.", UNDO_STATE_TRACKCFG);
	PreventUIRefresh(-1);
}


void TrackProcessor::ScrollTrackIntoView(MediaTrack* leftmosttrack) noexcept
{
	SetMixerScroll(leftmosttrack);
	ReaProject* project = ReaperUtils::GetProject();
	Main_OnCommandEx(VERTICAL_SCROLL_TRACK_INTO_VIEW, 0, project);
}
