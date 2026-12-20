// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <cstring>
#include <sstream>

#include "NoteRepeatProcessor.h"
#include "OscProcessor.h"
#include "ReaperUtils.h"


/**
 * Constructor.
 *
 * @param aModel The model to share data
 */
NoteRepeatProcessor::NoteRepeatProcessor(Model& aModel) : OscProcessor(aModel)
{
	// Intentionally empty
}


/** {@inheritDoc} */
void NoteRepeatProcessor::Process(std::deque<std::string>& path, int value) noexcept
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	MediaTrack* track = GetSelectedTrack(project, 0);
	if (!track)
		return;

	const char* cmd = SafeGet(path, 0);

	if (std::strcmp(cmd, "active") == 0)
	{
		EnableRepeatPlugin(project, track, value > 0);
		return;
	}

	Process(path, static_cast<double>(value));
}


/** {@inheritDoc} */
void NoteRepeatProcessor::Process(std::deque<std::string>& path, double value) noexcept
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	MediaTrack* track = GetSelectedTrack(project, 0);
	if (!track)
		return;

	const char* cmd = SafeGet(path, 0);

	if (std::strcmp(cmd, "rate") == 0)
	{
		this->SetParameter(project, track, NoteRepeatProcessor::MIDI_ARP_PARAM_RATE, value);
		return;
	}

	if (std::strcmp(cmd, "notelength") == 0)
	{
		this->SetParameter(project, track, NoteRepeatProcessor::MIDI_ARP_PARAM_NOTE_LENGTH, value);
		return;
	}

	if (std::strcmp(cmd, "mode") == 0)
	{
		this->SetParameter(project, track, NoteRepeatProcessor::MIDI_ARP_PARAM_MODE, value);
		return;
	}

	if (std::strcmp(cmd, "velocity") == 0)
	{
		this->SetParameter(project, track, NoteRepeatProcessor::MIDI_ARP_PARAM_VELOCITY, static_cast<int> (value) == 0 ? 127 : 0);
		return;
	}
}


void NoteRepeatProcessor::EnableRepeatPlugin(ReaProject* project, MediaTrack* track, bool enable) const noexcept
{
	PreventUIRefresh(1);
	const int position = TrackFX_AddByName(track, NoteRepeatProcessor::MIDI_ARP_PLUGIN, true, enable ? 1 : 0);
	if (position > -1)
	{
		// Note: 0x1000000 selects plugins on the record input FX chain
		TrackFX_SetEnabled(track, 0x1000000 + position, enable);
	}
	PreventUIRefresh(-1);
}


void NoteRepeatProcessor::SetParameter(ReaProject* project, MediaTrack* track, int parameterIndex, double value) const noexcept
{
	PreventUIRefresh(1);
	const int position = TrackFX_AddByName(track, NoteRepeatProcessor::MIDI_ARP_PLUGIN, true, 0);
	if (position > -1)
	{
		// Note: 0x1000000 selects plugins on the record input FX chain
		const int inputPosition = 0x1000000 + position;

		double minVal{};
		double maxVal{};
		TrackFX_GetParam(track, inputPosition, parameterIndex, &minVal, &maxVal);

		const double range = maxVal - minVal;
		if (range > 0)
			TrackFX_SetParamNormalized(track, inputPosition, parameterIndex, (value - minVal) / range);
	}
	PreventUIRefresh(-1);
}
