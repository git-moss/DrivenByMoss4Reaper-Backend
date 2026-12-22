// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_TRANSPORTPROCESSOR_H_
#define _DBM_TRANSPORTPROCESSOR_H_

#include <algorithm>
#include <cmath>
#include <vector>

#include "WrapperGSL.h"
#include "OscProcessor.h"
#include "ReaperUtils.h"
#include "StringUtils.h"


class AutomationProcessor : public OscProcessor
{
public:
	AutomationProcessor(Model& aModel) : OscProcessor(aModel) {};
	AutomationProcessor(const AutomationProcessor&) = delete;
	AutomationProcessor& operator=(const AutomationProcessor&) = delete;
	AutomationProcessor(AutomationProcessor&&) = delete;
	AutomationProcessor& operator=(AutomationProcessor&&) = delete;
	~AutomationProcessor() {};

	void Process(std::deque<std::string>& path) noexcept override {};
	void Process(std::deque<std::string>& path, const std::string& value) noexcept override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};

	void Process(std::deque<std::string>& path, int value) noexcept override
	{
		SetGlobalAutomationOverride(value);
	};

	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class PlayProcessor : public OscProcessor
{
public:
	PlayProcessor(Model& aModel) : OscProcessor(aModel) {};
	PlayProcessor(const PlayProcessor&) = delete;
	PlayProcessor& operator=(const PlayProcessor&) = delete;
	PlayProcessor(PlayProcessor&&) = delete;
	PlayProcessor& operator=(PlayProcessor&&) = delete;
	~PlayProcessor() {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		const int playState = GetPlayStateEx(ReaperUtils::GetProject());
		if (playState & 1)
			CSurf_OnPlay();
		else
		{
			CSurf_OnPause();
			if ((playState & 2) == 0)
				CSurf_OnPlay();
		}
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class StopProcessor : public OscProcessor
{
public:
	StopProcessor(Model& aModel) : OscProcessor(aModel) {};
	StopProcessor(const StopProcessor&) = delete;
	StopProcessor& operator=(const StopProcessor&) = delete;
	StopProcessor(StopProcessor&&) = delete;
	StopProcessor& operator=(StopProcessor&&) = delete;
	~StopProcessor() {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		CSurf_OnStop();
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class RecordProcessor : public OscProcessor
{
public:
	RecordProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		CSurf_OnRecord();
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class RepeatProcessor : public OscProcessor
{
public:
	RepeatProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		Main_OnCommandEx(TRANSPORT_REPEAT, 0, ReaperUtils::GetProject());
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class TimeProcessor : public OscProcessor
{
public:
	TimeProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path, int value) noexcept override
	{
		this->Process(path, static_cast<double> (value));
	};

	void Process(std::deque<std::string>& path, double value) noexcept override
	{
		ReaProject* const project = ReaperUtils::GetProject();

		if (path.empty())
		{
			const double end = GetProjectLength(project);
			SetEditCurPos2(project, SnapToGrid(project, value < end ? value : end), true, true);
			return;
		}

		const char* cmd = SafeGet(path, 0);
		if (std::strcmp(cmd, "beats") == 0)
		{
			// The value is in quarter notes
			const double time = TimeMap2_QNToTime(project, value);
			if (std::strcmp(SafeGet(path, 1), "nosnap") == 0)
				SetEditCurPos2(project, time, true, true);
			else
				SetEditCurPos2(project, SnapToGrid(project, (std::min)(time, GetProjectLength(project))), true, true);
			return;
		}

		if (std::strcmp(cmd, "loop") == 0)
		{
			double startOut;
			double endOut;
			GetSet_LoopTimeRange(false, true, &startOut, &endOut, false);

			const char* loopCmd = SafeGet(path, 1);
			// The value is in quarter notes
			double adjusted = TimeMap2_QNToTime(project, value);
			if (std::strcmp(SafeGet(path, 2), "nosnap") != 0)
				adjusted = SnapToGrid(project, adjusted);
			if (std::strcmp(loopCmd, "start") == 0)
			{
				// Keep the length in quarter notes since the tempo might be different at the new position
				const double lengthQN = TimeMap2_timeToQN(project, endOut) - TimeMap2_timeToQN(project, startOut);
				double end = TimeMap2_QNToTime(project, TimeMap2_timeToQN(project, adjusted) + lengthQN);
				GetSet_LoopTimeRange(true, true, &adjusted, &end, false);
			}
			else
			{
				GetSet_LoopTimeRange(true, true, &startOut, &adjusted, false);
			}
			return;
		}

		if (std::strcmp(cmd, "signature") == 0)
		{
			const int sig = static_cast<int> (value);
			const int numerator = sig % 100;
			const int denumerator = sig / 100;

			const double cursorPos = ReaperUtils::GetCursorPosition(project);
			SetTempoTimeSigMarker(project, -1, cursorPos, -1, -1.0, -1, numerator, denumerator, false);

			return;
		}
	};

	void Process(std::deque<std::string>& path) noexcept override {};
	void Process(std::deque<std::string>& path, const std::string& value) noexcept  override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
};

class TempoProcessor : public OscProcessor
{
public:
	TempoProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		if (path.empty())
			return;
		ReaProject* project = ReaperUtils::GetProject();
		const char* direction = SafeGet(path, 0);
		if (strcmp(direction, "+") == 0)
			Main_OnCommandEx(TEMPO_INC_SLOW, 0, project);
		else if (strcmp(direction, "++") == 0)
			Main_OnCommandEx(TEMPO_INC, 0, project);
		else if (strcmp(direction, "-") == 0)
			Main_OnCommandEx(TEMPO_DEC_SLOW, 0, project);
		else if (strcmp(direction, "--") == 0)
			Main_OnCommandEx(TEMPO_DEC, 0, project);
	};

	void Process(std::deque<std::string>& path, int value) noexcept override
	{
		CSurf_OnTempoChange(value);
	}

	void Process(std::deque<std::string>& path, double value) noexcept override
	{
		CSurf_OnTempoChange(value);
	}

	void Process(std::deque<std::string>& path, const std::string& value) noexcept  override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
};

class QuantizeProcessor : public OscProcessor
{
public:
	QuantizeProcessor(Model& aModel) : OscProcessor(aModel) {};

	/**
	 * Quantize the start of all notes of the active take of the first selected media item. The length of the
	 * notes is not changed.
	 *
	 * @param path Must be empty
	 * @param value The amount to move the notes towards the grid in the range of [0..1]
	 */
	void Process(std::deque<std::string>& path, double value) noexcept override
	{
		if (!path.empty() || value < 0.000001 || value > 1)
			return;

		ReaProject* project = ReaperUtils::GetProject();
		MediaItem* item = GetSelectedMediaItem(project, 0);
		if (item == nullptr)
			return;
		MediaItem_Take* take = GetActiveTake(item);
		if (take == nullptr || !TakeIsMIDI(take))
			return;

		int noteCount{ 0 };
		if (MIDI_CountEvts(take, &noteCount, nullptr, nullptr) == 0 || noteCount == 0)
			return;

		double grid{ 0 };
		double swing{ 0 };
		bool isMeasureGrid{ false };
		GetGrid(project, grid, swing, isMeasureGrid);
		if (!isMeasureGrid && grid <= 0)
			return;

		std::vector<QuantizedNote> notes;
		try
		{
			notes.reserve(noteCount);
		}
		catch (...)
		{
			// Out of memory
			return;
		}

		for (int id = 0; id < noteCount; id++)
		{
			double ppqStart{ 0 };
			double ppqEnd{ 0 };
			int channel{ 0 };
			int pitch{ 0 };
			if (!MIDI_GetNote(take, id, nullptr, nullptr, &ppqStart, &ppqEnd, &channel, &pitch, nullptr))
				return;

			const double start = MIDI_GetProjQNFromPPQPos(take, ppqStart);
			const double end = MIDI_GetProjQNFromPPQPos(take, ppqEnd);

			double measureStart{ 0 };
			double measureEnd{ 0 };
			TimeMap_QNToMeasures(project, start, &measureStart, &measureEnd);
			const double noteGrid = isMeasureGrid ? measureEnd - measureStart : grid;
			const double newStart = start + (GetClosestGridPosition(start, measureStart, measureEnd, noteGrid, swing) - start) * value;

			notes.push_back({ MIDI_GetPPQPosFromProjQN(take, newStart), MIDI_GetPPQPosFromProjQN(take, newStart + end - start), channel, pitch });
		}

		PreventUIRefresh(1);

		// Several notes with the same pitch cannot start at the same position, only keep the longest one (like Reaper does)
		for (int id = noteCount - 1; id >= 0; id--)
		{
			if (!IsCoveredByOtherNote(notes, id))
				continue;
			MIDI_DeleteNote(take, id);
			notes.erase(notes.begin() + id);
		}

		// Do not sort after each change, otherwise the indices of the notes might change while iterating
		constexpr bool noSort{ true };
		for (int id = 0; id < static_cast<int>(notes.size()); id++)
			MIDI_SetNote(take, id, nullptr, nullptr, &notes[id].start, &notes[id].end, nullptr, nullptr, nullptr, &noSort);
		MIDI_Sort(take);

		UpdateItemInProject(item);
		Undo_OnStateChange_Item(project, "Quantize notes", item);
		PreventUIRefresh(-1);
	};


	/**
	 * Get the position of the grid line which is closest to the given position. The grid starts again with
	 * each measure except if it is longer than a measure.
	 *
	 * @param position The position in quarter notes
	 * @param measureStart The start of the measure which contains the position in quarter notes
	 * @param measureEnd The end of the measure which contains the position in quarter notes
	 * @param grid The distance of the grid lines in quarter notes
	 * @param swing The swing amount [-1..1], moves each 2nd grid line by up to half of the grid distance
	 * @return The position of the grid line in quarter notes
	 */
	static double GetClosestGridPosition(double position, double measureStart, double measureEnd, double grid, double swing) noexcept
	{
		if (grid <= 0)
			return position;

		const bool isInMeasure = grid <= measureEnd - measureStart + 0.000001;
		const double origin = isInMeasure ? measureStart : 0;
		const long long index = static_cast<long long>(std::floor((position - origin) / grid));

		double result = position;
		double distance{ -1 };
		// A grid line which is moved by swing might be on the other side of the position
		for (long long i = index - 1; i <= index + 2; i++)
		{
			double line = origin + static_cast<double>(i) * grid;
			if (i % 2 != 0)
				line += swing * 0.5 * grid;
			if (isInMeasure)
				line = (std::min)((std::max)(line, measureStart), measureEnd);
			const double lineDistance = std::fabs(line - position);
			if (distance < 0 || lineDistance < distance)
			{
				distance = lineDistance;
				result = line;
			}
		}
		return result;
	}

	void Process(std::deque<std::string>& path) noexcept override {};
	void Process(std::deque<std::string>& path, const std::string& value) noexcept  override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};

private:
	/** The new position of a note in ticks. */
	struct QuantizedNote
	{
		double start;
		double end;
		int channel;
		int pitch;
	};


	/**
	 * Test if there is another note with the same channel, pitch and start which is at least as long.
	 *
	 * @param notes All notes
	 * @param index The index of the note to test
	 * @return True if there is such a note
	 */
	static bool IsCoveredByOtherNote(const std::vector<QuantizedNote>& notes, int index) noexcept
	{
		const QuantizedNote& note = notes[index];
		for (int i = 0; i < static_cast<int>(notes.size()); i++)
		{
			const QuantizedNote& other = notes[i];
			if (i != index && other.channel == note.channel && other.pitch == note.pitch && std::fabs(other.start - note.start) < 0.5 && other.end >= note.end)
				return true;
		}
		return false;
	}


	/**
	 * Get the grid to use for quantization. This is the grid of the MIDI editor if there is an active one
	 * otherwise the grid of the arranger.
	 *
	 * @param project The Reaper project
	 * @param grid Returns the distance of the grid lines in quarter notes
	 * @param swing Returns the swing amount, 0 if off
	 * @param isMeasureGrid Returns true if there is only a grid line at the start of each measure
	 */
	static void GetGrid(ReaProject* project, double& grid, double& swing, bool& isMeasureGrid) noexcept
	{
		HWND midiEditor = MIDIEditor_GetActive();
		if (midiEditor != nullptr && MIDIEditor_GetMode(midiEditor) != -1)
		{
			MediaItem_Take* editorTake = MIDIEditor_GetTake(midiEditor);
			if (editorTake != nullptr)
			{
				grid = MIDI_GetGrid(editorTake, &swing, nullptr);
				if (grid > 0)
					return;
			}
		}

		double division{ 0 };
		int swingMode{ 0 };
		double swingAmount{ 0 };
		GetSetProjectGrid(project, false, &division, &swingMode, &swingAmount);
		// The division is relative to a whole note
		grid = division * 4.0;
		swing = swingMode == 1 ? swingAmount : 0;
		isMeasureGrid = swingMode == 3;
	}
};

class MetronomeVolumeProcessor : public OscProcessor
{
public:
	MetronomeVolumeProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		if (path.empty())
			return;
		const char* direction = SafeGet(path, 0);
		const int val = strcmp(direction, "+") == 0 ? 1 : -1;
		// 2 = relative mode 2
		KBD_OnMainActionEx(999, 0x40 + val, -1, 2, GetMainHwnd(), nullptr);
	};

	void Process(std::deque<std::string>& path, int value) noexcept override
	{
		// 0 = absolute
		KBD_OnMainActionEx(999, value, -1, 0, GetMainHwnd(), nullptr);
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept  override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class UndoProcessor : public OscProcessor
{
public:
	UndoProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		Undo_DoUndo2(ReaperUtils::GetProject());
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept  override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class RedoProcessor : public OscProcessor
{
public:
	RedoProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		Undo_DoRedo2(ReaperUtils::GetProject());
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept  override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class CursorProcessor : public OscProcessor
{
public:
	CursorProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path, int value) noexcept override
	{
		CSurf_OnArrow(value, 0);
	};

	void Process(std::deque<std::string>& path) noexcept override {};
	void Process(std::deque<std::string>& path, const std::string& value) noexcept override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

class RefreshProcessor : public OscProcessor
{
public:
	RefreshProcessor(Model& aModel) : OscProcessor(aModel) {};

	void Process(std::deque<std::string>& path) noexcept override
	{
		try
		{
			this->model.SetDump();
		}
		catch (...)
		{
			// Ignore
		}
	};

	void Process(std::deque<std::string>& path, const std::string& value) noexcept  override {};
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};
	void Process(std::deque<std::string>& path, double value) noexcept override {};
};

#endif /* _DBM_TRANSPORTPROCESSOR_H_ */
