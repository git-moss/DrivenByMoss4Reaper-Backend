// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include "ClipProcessor.h"
#include "ReaperUtils.h"
#include "ReaDebug.h"


/**
 * Constructor.
 *
 * @param aModel The model to share data
 */
ClipProcessor::ClipProcessor(Model& aModel) : OscProcessor(aModel)
{
	// Intentionally empty
}


/** {@inheritDoc} */
void ClipProcessor::Process(std::deque<std::string>& path) noexcept
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	if (CountSelectedMediaItems(project) == 0)
		return;
	MediaItem* item = GetSelectedMediaItem(project, 0);
	if (item == nullptr)
		return;

	const char* cmd = SafeGet(path, 0);

	if (std::strcmp(cmd, "clear") == 0)
	{
		// Remove all MIDI events from the clip (midi item)
		this->ClearNotes(project, item, -1, -1);
		return;
	}

	if (std::strcmp(cmd, "duplicate") == 0)
	{
		// Item: Duplicate items
		Main_OnCommandEx(DUPLICATE_ITEMS, 0, project);
		return;
	}

	if (std::strcmp(cmd, "duplicateContent") == 0)
	{
		Undo_BeginBlock2(project);

		PreventUIRefresh(1);

		// Item: Duplicate items
		Main_OnCommandEx(DUPLICATE_ITEMS, 0, project);

		// Select source item
		int iTrue = 1;
		GetSetMediaItemInfo(item, "B_UISEL", &iTrue);

		// Item: Glue items
		Main_OnCommandEx(GLUE_ITEMS, 0, project);

		PreventUIRefresh(-1);

		Undo_EndBlock2(project, "Duplicate content of clip", UNDO_STATE_ALL);
		return;
	}

	if (std::strcmp(cmd, "note") == 0)
	{
		if (path.size() < 3)
			return;
		const int pitch = std::atoi(SafeGet(path, 1));
		const char* noteCmd = SafeGet(path, 2);

		// Clear all notes with a specific pitch
		if (std::strcmp(noteCmd, "clear") == 0)
		{
			const int channel = atoi(SafeGet(path, 3));
			this->ClearNotes(project, item, channel, pitch);
			return;
		}

		return;
	}
}


/** {@inheritDoc} */
void ClipProcessor::Process(std::deque<std::string>& path, double value) noexcept
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	if (CountSelectedMediaItems(project) == 0)
		return;
	MediaItem* item = GetSelectedMediaItem(project, 0);
	if (item == nullptr)
		return;

	const char* cmd = SafeGet(path, 0);

	if (std::strcmp(cmd, "start") == 0)
	{
		PreventUIRefresh(1);
		SetMediaItemInfo_Value(item, "D_POSITION", TimeMap2_QNToTime(project, value));
		PreventUIRefresh(-1);
		return;
	}

	if (std::strcmp(cmd, "end") == 0)
	{
		PreventUIRefresh(1);
		const double itemStart = GetMediaItemInfo_Value(item, "D_POSITION");
		SetMediaItemInfo_Value(item, "D_LENGTH", TimeMap2_QNToTime(project, value) - itemStart);
		PreventUIRefresh(-1);
		return;
	}

	if (std::strcmp(cmd, "transpose") == 0)
	{
		this->TransposeClip(project, item, static_cast<int>(value));
		return;
	}

	if (std::strcmp(cmd, "note") == 0)
	{
		if (path.size() < 3)
			return;
		const int pitch = std::atoi(SafeGet(path, 1));
		const char* noteCmd = SafeGet(path, 2);

		const int channel = atoi(SafeGet(path, 3));

		if (std::strcmp(noteCmd, "clear") == 0)
		{
			this->ClearNote(project, item, channel, pitch, value, std::atof(SafeGet(path, 4)));
			return;
		}

		// Clear all notes at a specific position
		if (std::strcmp(noteCmd, "clearPosition") == 0)
		{
			this->ClearNotesAtPosition(project, item, channel, value, std::atof(SafeGet(path, 4)));
			return;
		}

		if (std::strcmp(noteCmd, "moveY") == 0)
		{
			const int newPitch = atoi(SafeGet(path, 4));
			this->MoveNoteY(project, item, channel, pitch, newPitch, value, std::atof(SafeGet(path, 5)));
			return;
		}

		return;
	}

	if (std::strcmp(cmd, "loop") == 0)
	{
		SetMediaItemInfo_Value(item, "B_LOOPSRC", value > 0);
		return;
	}
}


/** {@inheritDoc} */
void ClipProcessor::Process(std::deque<std::string>& path, const std::string& value) noexcept
{
	if (path.empty())
		return;

	ReaProject* project = ReaperUtils::GetProject();
	if (CountSelectedMediaItems(project) == 0)
		return;
	MediaItem* item = GetSelectedMediaItem(project, 0);
	if (item == nullptr)
		return;

	const char* cmd = SafeGet(path, 0);

	if (std::strcmp(cmd, "color") == 0)
	{
		SetColorOfClip(project, item, value);
		return;
	}

	if (std::strcmp(cmd, "name") == 0)
	{
		SetNameOfClip(project, item, value);
		return;
	}

	if (std::strcmp(cmd, "range") == 0)
	{
		const std::vector<std::string> parts = this->SplitString(value, ' ');
		if (parts.size() == 2)
			SetRangeOfClip(project, item, std::atof(SafeGet(parts, 0)), std::atof(SafeGet(parts, 1)));
		return;
	}

	if (std::strcmp(cmd, "insertFile") == 0)
	{
		InsertMedia(value.c_str(), 3);
		return;
	}

	if (std::strcmp(cmd, "note") == 0)
	{
		if (path.size() < 3)
			return;

		MediaItem_Take* take = GetActiveTake(item);
		if (take == nullptr || !TakeIsMIDI(take))
			return;

		const int pitch = std::atoi(SafeGet(path, 1));
		const char* noteCmd = SafeGet(path, 2);

		std::vector<std::string> parts = this->SplitString(value, ' ');
		if (parts.size() != 6)
			return;

		const double pos = std::atof(SafeGet(parts, 0));
		const double length = std::atof(SafeGet(parts, 1));
		const int velocity = std::atoi(SafeGet(parts, 2));
		const int channel = std::atoi(SafeGet(parts, 3));
		const bool isMuted = std::atoi(SafeGet(parts, 4)) > 0;
		const double stepLength = std::atof(SafeGet(parts, 5));

		const double ppqPosStart = this->GetPPQPosition(project, item, take, pos);
		const double ppqPosEnd = this->GetPPQPosition(project, item, take, pos + length);

		if (std::strcmp(noteCmd, "toggle") == 0)
		{
			PreventUIRefresh(1);
			if (!ClearNote(project, item, channel, pitch, pos, stepLength))
			{
				MIDI_InsertNote(take, false, isMuted, ppqPosStart, ppqPosEnd, channel, pitch, velocity, nullptr);
				UpdateItemInProject(item);
				Undo_OnStateChange_Item(project, "Insert note", item);
			}
			PreventUIRefresh(-1);
			return;
		}

		if (std::strcmp(noteCmd, "set") == 0)
		{
			PreventUIRefresh(1);
			MIDI_InsertNote(take, false, isMuted, ppqPosStart, ppqPosEnd, channel, pitch, velocity, nullptr);
			UpdateItemInProject(item);
			Undo_OnStateChange_Item(project, "Insert note", item);
			PreventUIRefresh(-1);
			return;
		}

		if (std::strcmp(noteCmd, "update") == 0)
		{
			this->UpdateNote(project, item, channel, pitch, pos, stepLength, length, velocity, isMuted);
			return;
		}

		return;
	}
}


/**
 * Set the color of a clip.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param value The encoded RGB value, e.g. RGB(red,green,blue)
 */
void ClipProcessor::SetColorOfClip(ReaProject* project, MediaItem* item, const std::string& value) noexcept
{
	int red{ 0 };
	int green{ 0 };
	int blue{ 0 };
	try
	{
		std::cmatch result{};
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

	PreventUIRefresh(1);
	SetMediaItemInfo_Value(item, "I_CUSTOMCOLOR", ColorToNative(red, green, blue) | SET_COLOR);
	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, "Set clip color", item);
	PreventUIRefresh(-1);
}


/**
 * Set the name of a clip.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param value The name
 */
void ClipProcessor::SetNameOfClip(ReaProject* project, MediaItem* item, const std::string& value) noexcept
{
	const double activeTakeIndex = GetMediaItemInfo_Value(item, "I_CURTAKE");
	if (activeTakeIndex < 0)
		return;
	MediaItem_Take* take = GetMediaItemTake(item, static_cast<int>(activeTakeIndex));
	if (take == nullptr)
		return;

	PreventUIRefresh(1);
	// There is no way to fix this warning
	DISABLE_WARNING_NO_C_STYLE_CONVERSION
	GetSetMediaItemTakeInfo(take, "P_NAME", (void*) value.c_str());
	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, "Set name of active take", item);
	PreventUIRefresh(-1);
}


/**
 * Trim the clip to the given range. The content of the clip keeps its position on the timeline.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param start The new start in quarter notes relative to the current start of the item
 * @param end The new end in quarter notes relative to the current start of the item
 */
void ClipProcessor::SetRangeOfClip(ReaProject* project, MediaItem* item, double start, double end) noexcept
{
	if (start < 0 || end <= start)
		return;

	const double itemStart = GetMediaItemInfo_Value(item, "D_POSITION");
	const double itemStartQN = TimeMap2_timeToQN(project, itemStart);
	const double newStart = start > 0 ? TimeMap2_QNToTime(project, itemStartQN + start) : itemStart;
	const double newEnd = TimeMap2_QNToTime(project, itemStartQN + end);

	PreventUIRefresh(1);

	if (start > 0)
	{
		// Move the content in the opposite direction
		const int takes = CountTakes(item);
		for (int i = 0; i < takes; i++)
		{
			MediaItem_Take* take = GetTake(item, i);
			if (take == nullptr)
				continue;
			const double offset = (newStart - itemStart) * GetMediaItemTakeInfo_Value(take, "D_PLAYRATE");
			SetMediaItemTakeInfo_Value(take, "D_STARTOFFS", GetMediaItemTakeInfo_Value(take, "D_STARTOFFS") + offset);
		}
		SetMediaItemInfo_Value(item, "D_POSITION", newStart);
	}
	SetMediaItemInfo_Value(item, "D_LENGTH", newEnd - newStart);

	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, "Set range of clip", item);
	PreventUIRefresh(-1);
}


/**
 * Transpose all notes in the given media item.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param transpose The value to transpose up or down (negative)
 */
void ClipProcessor::TransposeClip(ReaProject* project, MediaItem* item, int transpose) noexcept
{
	const int takes = CountTakes(item);
	if (takes == 0)
		return;

	PreventUIRefresh(1);

	// Do not sort after each change, otherwise the indices of the notes might change while iterating
	constexpr bool noSort{ true };
	int noteCount{ 0 };
	for (int i = 0; i < takes; i++)
	{
		MediaItem_Take* take = GetTake(item, i);
		if (take && TakeIsMIDI(take) && MIDI_CountEvts(take, &noteCount, nullptr, nullptr))
		{
			for (int n = 0; n < noteCount; n++)
			{
				int pitch;
				MIDI_GetNote(take, n, nullptr, nullptr, nullptr, nullptr, nullptr, &pitch, nullptr);
				pitch += transpose;
				// Do not change notes which would leave the valid range
				if (pitch < 0 || pitch > 127)
					continue;
				MIDI_SetNote(take, n, nullptr, nullptr, nullptr, nullptr, nullptr, &pitch, nullptr, &noSort);
			}
			MIDI_Sort(take);
		}
	}

	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, "Transpose selected midi item notes", item);
	PreventUIRefresh(-1);
}


/**
 * Delete all notes of a certain pitch.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param channel The MIDI channel of the note to delete
 * @param pitch The pitch of the notes to delete
 */
void ClipProcessor::ClearNotes(ReaProject* project, MediaItem* item, int channel, int pitch) noexcept
{
	MediaItem_Take* take = GetActiveTake(item);
	if (take == nullptr || !TakeIsMIDI(take))
		return;

	int noteCount;
	if (MIDI_CountEvts(take, &noteCount, nullptr, nullptr) == 0)
		return;

	PreventUIRefresh(1);

	if (channel == -1 && pitch == -1)
	{
		for (int id = noteCount - 1; id >= 0; id--)
			MIDI_DeleteNote(take, id);
	}
	else
	{
		int midiChannel{ 0 };
		int notePitch{ 0 };
		for (int id = noteCount - 1; id >= 0; id--)
		{
			MIDI_GetNote(take, id, nullptr, nullptr, nullptr, nullptr, &midiChannel, &notePitch, nullptr);
			if (channel == midiChannel && pitch == notePitch)
				MIDI_DeleteNote(take, id);
		}
	}

	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, "Delete notes", item);

	PreventUIRefresh(-1);
}


/**
 * Delete the notes of a certain pitch which start in a step.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param channel The MIDI channel of the note to delete
 * @param pitch The pitch of the note to delete
 * @param position The start of the step in quarter notes relative to the start of the item
 * @param stepLength The length of the step in quarter notes
 * @return True if at least one note was found and deleted
 */
bool ClipProcessor::ClearNote(ReaProject* project, MediaItem* item, int channel, int pitch, double position, double stepLength) noexcept
{
	return this->DeleteNotes(project, item, channel, pitch, position, stepLength, "Delete note");
}


/**
 * Delete all notes which start in a step.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param channel The MIDI channel of the note to delete
 * @param position The start of the step in quarter notes relative to the start of the item
 * @param stepLength The length of the step in quarter notes
 * @return True if at least one note was found and deleted
 */
bool ClipProcessor::ClearNotesAtPosition(ReaProject* project, MediaItem* item, int channel, double position, double stepLength) noexcept
{
	return this->DeleteNotes(project, item, channel, -1, position, stepLength, "Delete notes at position");
}


/**
 * Delete all notes which start in a step.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param channel The MIDI channel of the notes to delete
 * @param pitch The pitch of the notes to delete, -1 for all pitches
 * @param position The start of the step in quarter notes relative to the start of the item
 * @param stepLength The length of the step in quarter notes
 * @param undoText The text to use for the undo point
 * @return True if at least one note was found and deleted
 */
bool ClipProcessor::DeleteNotes(ReaProject* project, MediaItem* item, int channel, int pitch, double position, double stepLength, const char* undoText) noexcept
{
	MediaItem_Take* take = GetActiveTake(item);
	if (take == nullptr || !TakeIsMIDI(take))
		return false;

	const std::vector<int> ids = this->GetNotesInStep(project, item, take, channel, pitch, position, stepLength);
	if (ids.empty())
		return false;

	PreventUIRefresh(1);

	// Delete from the end to keep the indices of the remaining notes valid
	for (auto it = ids.rbegin(); it != ids.rend(); ++it)
		MIDI_DeleteNote(take, *it);
	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, undoText, item);

	PreventUIRefresh(-1);

	return true;
}


/**
 * Change the pitch of the notes of a certain pitch which start in a step.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param channel The MIDI channel of the note
 * @param pitch The current pitch of the note
 * @param newPitch The new pitch of the note
 * @param position The start of the step in quarter notes relative to the start of the item
 * @param stepLength The length of the step in quarter notes
 * @return True if at least one note was found and changed
 */
bool ClipProcessor::MoveNoteY(ReaProject* project, MediaItem* item, int channel, int pitch, int newPitch, double position, double stepLength) noexcept
{
	MediaItem_Take* take = GetActiveTake(item);
	if (take == nullptr || !TakeIsMIDI(take))
		return false;

	const std::vector<int> ids = this->GetNotesInStep(project, item, take, channel, pitch, position, stepLength);
	if (ids.empty())
		return false;

	PreventUIRefresh(1);

	// Do not sort after each change, otherwise the indices of the notes might change while iterating
	constexpr bool noSort{ true };
	for (const int id : ids)
		MIDI_SetNote(take, id, nullptr, nullptr, nullptr, nullptr, nullptr, &newPitch, nullptr, &noSort);
	MIDI_Sort(take);
	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, "Change note pitch", item);

	PreventUIRefresh(-1);

	return true;
}


/**
 * Change the length, velocity and mute state of a note which starts in a step. The start of the note is
 * not changed. If there are several notes it is the last one since this is the one displayed on the
 * controller.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param channel The MIDI channel of the note
 * @param pitch The pitch of the note
 * @param position The start of the step in quarter notes relative to the start of the item
 * @param stepLength The length of the step in quarter notes
 * @param length The new length of the note in quarter notes
 * @param velocity The new velocity of the note
 * @param isMuted The new mute state of the note
 * @return True if the note was found and changed
 */
bool ClipProcessor::UpdateNote(ReaProject* project, MediaItem* item, int channel, int pitch, double position, double stepLength, double length, int velocity, bool isMuted) noexcept
{
	MediaItem_Take* take = GetActiveTake(item);
	if (take == nullptr || !TakeIsMIDI(take))
		return false;

	const std::vector<int> ids = this->GetNotesInStep(project, item, take, channel, pitch, position, stepLength);
	if (ids.empty())
		return false;

	const int id = ids.back();
	double ppqStart{ 0 };
	MIDI_GetNote(take, id, nullptr, nullptr, &ppqStart, nullptr, nullptr, nullptr, nullptr);
	const double ppqEnd = MIDI_GetPPQPosFromProjQN(take, MIDI_GetProjQNFromPPQPos(take, ppqStart) + length);

	PreventUIRefresh(1);
	MIDI_SetNote(take, id, nullptr, &isMuted, nullptr, &ppqEnd, nullptr, nullptr, &velocity, nullptr);
	UpdateItemInProject(item);
	Undo_OnStateChange_Item(project, "Change note", item);
	PreventUIRefresh(-1);

	return true;
}


/**
 * Convert a position in a clip to the MIDI ticks of its' source. Both are only identical if the
 * start of the clip is not trimmed.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param take The media item take
 * @param position The position in quarter notes relative to the start of the item
 * @return The position in MIDI ticks
 */
double ClipProcessor::GetPPQPosition(ReaProject* project, MediaItem* item, MediaItem_Take* take, double position) noexcept
{
	const double itemStart = TimeMap2_timeToQN(project, GetMediaItemInfo_Value(item, "D_POSITION"));
	return MIDI_GetPPQPosFromProjQN(take, itemStart + position);
}


/**
 * Get the indices of all notes which start in a step. This must find the same notes which are displayed in
 * the step on the controller, see CursorClipImpl.updateNote in the Java code.
 *
 * @param project The Reaper project
 * @param item The media item
 * @param take The media item take
 * @param channel The MIDI channel of the notes
 * @param pitch The pitch of the notes, -1 for all pitches
 * @param position The start of the step in quarter notes relative to the start of the item
 * @param stepLength The length of the step in quarter notes
 * @return The indices of the notes in ascending order
 */
std::vector<int> ClipProcessor::GetNotesInStep(ReaProject* project, MediaItem* item, MediaItem_Take* take, int channel, int pitch, double position, double stepLength) noexcept
{
	std::vector<int> ids;

	int noteCount{ 0 };
	if (stepLength <= 0 || MIDI_CountEvts(take, &noteCount, nullptr, nullptr) == 0)
		return ids;

	const double stepStart = position - STEP_EPSILON * stepLength;
	const double ppqStart = this->GetPPQPosition(project, item, take, stepStart);
	const double ppqEnd = this->GetPPQPosition(project, item, take, stepStart + stepLength);

	int midiChannel{ 0 };
	int notePitch{ 0 };
	double startppqpos{ -1 };
	for (int id = 0; id < noteCount; id++)
	{
		MIDI_GetNote(take, id, nullptr, nullptr, &startppqpos, nullptr, &midiChannel, &notePitch, nullptr);
		if (channel != midiChannel || (pitch != -1 && pitch != notePitch))
			continue;
		if (startppqpos < ppqStart || startppqpos >= ppqEnd)
			continue;
		try
		{
			ids.push_back(id);
		}
		catch (...)
		{
			// Out of memory
			return ids;
		}
	}
	return ids;
}
