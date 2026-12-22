// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include "WrapperGSL.h"
#include "Collectors.h"
#include "Track.h"


/**
 * Constructor.
 */
Track::Track() noexcept
{
	// To make the MS analyzer happy...
	try
	{
		this->name = "";
		this->type = "";
	}
	catch (...)
	{
		return;
	}
}


/**
 * Collect the (changed) track data.
 *
 * @param ss The stream where to append the formatted data
 * @param project The current Reaper project
 * @param track The track
 * @param trackIndex The index of the track
 * @param slowUpdate If true, also update the data on the slow thread
 * @param dump If true all data is collected not only the changed one since the last call
 */
void Track::CollectData(std::ostringstream& ss, ReaProject* project, MediaTrack* track, int trackIndex, const bool& slowUpdate, const bool& dump)
{
	std::ostringstream das;
	das << "/track/" << trackIndex << "/";
	const std::string trackAddress = das.str();

	const double cursorPos = ReaperUtils::GetCursorPosition(project);

	// Track exists flag and number of track
	this->exists = Collectors::CollectIntValue(ss, (trackAddress + "exists").c_str(), this->exists, 1, dump);
	this->number = Collectors::CollectIntValue(ss, (trackAddress + "number").c_str(), this->number, trackIndex, dump);
	this->depth = Collectors::CollectIntValue(ss, (trackAddress + "depth").c_str(), this->depth, GetTrackDepth(track), dump);

	// Track name
	std::string tempName(NAME_LENGTH, 0);
	char* tempNamePointer = &*tempName.begin();

	const bool result = GetTrackName(track, tempNamePointer, NAME_LENGTH);
	this->name = Collectors::CollectStringValue(ss, (trackAddress + "name").c_str(), this->name, result ? tempName : "", dump);

	// Track type (GROUP or HYBRID), isGroupExpanded, select, mute, solo, recarm and monitor states
	int trackState{};
	GetTrackState(track, &trackState);
	const bool isGroup = (trackState & 1) > 0;
	this->type = Collectors::CollectStringValue(ss, (trackAddress + "type").c_str(), this->type, isGroup ? "GROUP" : "HYBRID", dump);
	const int folderCompact = *static_cast<int*> (GetSetMediaTrackInfo(track, "I_FOLDERCOMPACT", nullptr));
	this->isGroupExpanded = Collectors::CollectIntValue(ss, (trackAddress + "isGroupExpanded").c_str(), this->isGroupExpanded, folderCompact == 0 ? 1 : 0, dump);
	const int selected = (trackState & 2) > 0 ? 1 : 0;
	this->isSelected = Collectors::CollectIntValue(ss, (trackAddress + "select").c_str(), this->isSelected, selected, dump);
	this->mute = Collectors::CollectIntValue(ss, (trackAddress + "mute").c_str(), this->mute, this->GetMute(track, cursorPos, trackState), dump);
	this->solo = Collectors::CollectIntValue(ss, (trackAddress + "solo").c_str(), this->solo, (trackState & 16) > 0 ? 1 : 0, dump);
	this->recArmed = Collectors::CollectIntValue(ss, (trackAddress + "recarm").c_str(), this->recArmed, (trackState & 64) > 0 ? 1 : 0, dump);

	const int monitorNew = static_cast<int> (GetMediaTrackInfo_Value(track, "I_RECMON"));
	this->monitor = Collectors::CollectIntValue(ss, trackAddress + "monitor", this->monitor, monitorNew == 1 ? 1 : 0, dump);
	this->autoMonitor = Collectors::CollectIntValue(ss, trackAddress + "autoMonitor", this->autoMonitor, monitorNew == 2 ? 1 : 0, dump);

	const int recModeNew = static_cast<int> (GetMediaTrackInfo_Value(track, "I_RECMODE"));
	this->overdub = Collectors::CollectIntValue(ss, trackAddress + "overdub", this->overdub, recModeNew == 7 ? 1 : 0, dump);

	// Reaper has no function to read the locked state and the input quantization of a track, therefore use the
	// values which are stored when they are changed. They are saved in the project
	if (slowUpdate || dump)
	{
		bool isInactive = GetExtendedState(track, EXT_INACTIVE) == "1";
		// The user might have activated the track in Reaper, in that case it is not muted anymore. Remove the
		// stored value as well otherwise the track would be inactive again when it is muted the next time
		if (isInactive && (trackState & 8) == 0)
		{
			SetExtendedState(track, EXT_INACTIVE, "");
			isInactive = false;
		}
		this->isActivated = Collectors::CollectIntValue(ss, trackAddress + "active", this->isActivated, isInactive ? 0 : 1, dump);
		const double inputQuantizationNew = std::atoi(GetExtendedState(track, EXT_INPUT_QUANTIZATION).c_str()) / 1000.0;
		this->inputQuantization = Collectors::CollectDoubleValue(ss, trackAddress + "inQuantResolution", this->inputQuantization, inputQuantizationNew, dump);
	}

	// Track color
	int red {-1};
	int green {-1};
	int blue {-1};
	const int nativeColor = GetTrackColor(track);
	if (nativeColor != 0)
		ColorFromNative(nativeColor & 0xFEFFFFFF, &red, &green, &blue);
	this->color = Collectors::CollectStringValue(ss, trackAddress + "color", this->color, Collectors::FormatColor(red, green, blue), dump);

	// Track volume and pan
	const double volDB = this->GetVolume(track, cursorPos);
	this->volume = Collectors::CollectDoubleValue(ss, trackAddress + "volume", this->volume, DB2SLIDER(volDB) / 1000.0, dump);
	this->volumeStr = Collectors::CollectStringValue(ss, trackAddress + "volume/str", this->volumeStr, Collectors::FormatDB(volDB), dump);
	const double panVal = this->GetPan(track, cursorPos);
	this->pan = Collectors::CollectDoubleValue(ss, trackAddress + "pan", this->pan, (panVal + 1) / 2, dump);
	this->panStr = Collectors::CollectStringValue(ss, trackAddress + "pan/str", this->panStr, Collectors::FormatPan(panVal), dump);

	// VU and automation mode
	const double peakLeft = Track_GetPeakInfo(track, 0);
	const double peakRight = Track_GetPeakInfo(track, 1);
	const double peakHoldLeft = Track_GetPeakHoldDB(track, 0, false);
	const double peakHoldRight = Track_GetPeakHoldDB(track, 1, false);

	this->vu = Collectors::CollectDoubleValue(ss, trackAddress + "vu", this->vu, ReaperUtils::ValueToVURange((peakLeft + peakRight) / 2.0), dump);
	this->vuLeft = Collectors::CollectDoubleValue(ss, trackAddress + "vuleft", this->vuLeft, ReaperUtils::ValueToVURange(peakLeft), dump);
	this->vuRight = Collectors::CollectDoubleValue(ss, trackAddress + "vuright", this->vuRight, ReaperUtils::ValueToVURange(peakRight), dump);
	this->vuHoldLeft = Collectors::CollectDoubleValue(ss, trackAddress + "vuholdleft", this->vuHoldLeft, peakHoldLeft * 100.0, dump);
	this->vuHoldRight = Collectors::CollectDoubleValue(ss, trackAddress + "vuholdright", this->vuHoldRight, peakHoldRight * 100.0, dump);

	// Sends
	const int numSends = GetTrackNumSends(track, 0);
	for (int sendCounter = 0; sendCounter < numSends; sendCounter++)
		this->GetSend(sendCounter)->CollectData(ss, project, track, sendCounter, trackAddress, dump);
	this->sendCount = Collectors::CollectIntValue(ss, trackAddress + "send/count", this->sendCount, numSends, dump);
}


/**
 * Get a send.
 *
 * @param index The index of the send.
 * @return The send, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Send>& Track::GetSend(const int index)
{
	const std::lock_guard<std::mutex> lock(this->sendlock);

	const int diff = index - gsl::narrow_cast<int>(this->sends.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->sends.push_back(std::make_unique<Send>());
	}
	return this->sends.at(index);
}


/**
 * Store a value in the extended state of a track. It is saved with the project.
 *
 * @param track The track
 * @param name The name of the state
 * @param value The value to store, if empty the state is removed
 */
void Track::SetExtendedState(MediaTrack* track, const char* name, const std::string& value) noexcept
{
	try
	{
		std::string buffer = value;
		buffer.push_back('\0');
		GetSetMediaTrackInfo_String(track, name, &buffer.front(), true);
	}
	catch (...)
	{
		// Out of memory
	}
}


/**
 * Get a value from the extended state of a track.
 *
 * @param track The track
 * @param name The name of the state
 * @return The value, empty if not present
 */
std::string Track::GetExtendedState(MediaTrack* track, const char* name)
{
	// The function expects a large buffer
	char buffer[2048] = {};
	DISABLE_WARNING_ARRAY_POINTER_DECAY
	return GetSetMediaTrackInfo_String(track, name, buffer, false) ? buffer : "";
}


double Track::GetVolume(MediaTrack* track, double position) const noexcept
{
	if (ReaperUtils::IsAutomationActive(track))
	{
		TrackEnvelope* envelope = GetTrackEnvelopeByName(track, "Volume");
		if (envelope != nullptr)
			return ReaperUtils::ValueToDB(ReaperUtils::GetEnvelopeValueAtPosition(envelope, position));
	}
	return ReaperUtils::ValueToDB(GetMediaTrackInfo_Value(track, "D_VOL"));
}


double Track::GetPan(MediaTrack* track, double position) const noexcept
{
	if (ReaperUtils::IsAutomationActive(track))
	{
		TrackEnvelope* envelope = GetTrackEnvelopeByName(track, "Pan");
		if (envelope != nullptr)
		{
			// Higher values are left!
			return -1 * ReaperUtils::GetEnvelopeValueAtPosition(envelope, position);
		}
	}
	return GetMediaTrackInfo_Value(track, "D_PAN");
}


int Track::GetMute(MediaTrack* track, double position, int trackState) const noexcept
{
	if (ReaperUtils::IsAutomationActive(track))
	{
		TrackEnvelope* envelope = GetTrackEnvelopeByName(track, "Mute");
		if (envelope != nullptr)
		{
			// The envelope is inverted!
			return ReaperUtils::GetEnvelopeValueAtPosition(envelope, position) > 0 ? 0 : 1;
		}
	}
	return (trackState & 8) > 0 ? 1 : 0;
}
