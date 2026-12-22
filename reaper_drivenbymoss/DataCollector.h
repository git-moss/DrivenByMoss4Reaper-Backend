// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_DATACOLLECTOR_H_
#define _DBM_DATACOLLECTOR_H_

#include <chrono>
#include <map>
#include <mutex>
#include <memory>
#include <string>
#include <sstream>
#include <vector>

#include "Model.h"
#include "ActionProcessor.h"


/**
 * Collects all data from the Reaper model.
 */
class DataCollector // NOLINT(clang-analyzer-optin.performance.Padding): Fields are grouped by topic
{
public:
	static const int TIME_LENGTH{ 20 };

	DataCollector(Model& aModel);
	virtual ~DataCollector() = default;
	DataCollector(const DataCollector&) = delete;
	DataCollector& operator=(const DataCollector&) = delete;
	DataCollector(DataCollector&&) = delete;
	DataCollector& operator=(DataCollector&&) = delete;

	std::string CollectData(const bool& dump, ActionProcessor& actionProcessor);

	void EnableUpdate(std::string processor, bool enable);
	void DelayUpdate(std::string processor);

private:
	static std::string GetPresetName(MediaTrack* track, int deviceIndex);
	const static int DELAY{ 300 };
	static const int SLOW_UPDATE{ 16 };
	// The number of digits to use for positions, the default (6) is not sufficient for positions above 1000
	static const int POSITION_PRECISION{ 10 };

	std::map<std::string, bool> disableUpdateMap;
	std::map<std::string, long long> delayUpdateMap;
	std::mutex delayMutex;

	int slowCounter{ 0 };


	Model& model;
	MediaTrack* selectedTrack{ nullptr };
	ReaProject* sessionProject{ nullptr };
	int projectState{ -1 };

	// Global values
	std::string preRoll{};
	std::string preRollMeasures{};

	// Project values
	std::string projectName{};
	int projectEngine{};
	int canUndo{ 1 };
	int canRedo{ 1 };
	int isDirty{ 0 };

	// Track values
	int pinnedTrack{ -1 };

	// Clip values
	int clipExists{ -1 };
	std::string clipColor{};
	double clipMusicalStart{};
	double clipMusicalEnd{};
	double clipMusicalPlayPosition{};
	int clipLoopIsEnabled{};
	std::string playingNotesStr{};
	// Note hash
	std::string noteHash{};
	std::string notesStr{};
	std::string formattedClips{};

	// Transport values
	int globalTimesig{ -1 };
	int globalDenomOut{ -1 };
	double playPosition{};
	double playPositionQN{};
	std::string strPlayPosition{};
	std::string strBeatPosition{};
	int play{};
	int record{};
	int repeat{};
	double tempo{};
	int followPlayback{ 0 };
	double loopStart{};
	double loopLength{};
	int punchMode{ 0 };
	int mixerDevices{ 0 };
	int mixerSends{ 0 };
	int mixerParameters{ 0 };
	double loopStartQN{};
	double loopEndQN{};
	std::string strLoopStart{};
	std::string strLoopLength{};
	std::string strLoopStartBeat{};
	std::string strLoopLengthBeat{};
	int automationMode{};
	double visiblePixelsPerSecond{};

	// Click / metronome values
	int metronome{};
	int prerollClick{};
	double metronomeVolume{};
	std::string metronomeVolumeStr;

	// Master track values
	int masterSelected{};
	int masterMute{};
	int masterSolo{};
	std::string masterVolumeStr{};
	std::string masterPanStr{};
	double masterVU{ 0.0 };
	double masterVULeft{ 0.0 };
	double masterVURight{ 0.0 };
	std::string masterColor;

	// Device values
	int deviceExists{ -1 };
	int devicePosition{ -1 };
	int deviceWindow{ -1 };
	int deviceExpanded{ -1 };
	std::string deviceName{};
	std::string devicePreset{};
	int deviceBypass{};
	GUID selectedDeviceID{};
	int deviceNested{ 0 };
	int deviceContainerSize{ -1 };
	int touchedParam{ -1 };
	std::vector<std::string> deviceSiblings;
	std::vector<int> deviceSiblingsSelection;
	std::vector<int> deviceSiblingsBypass;
	std::vector<int> deviceSiblingsPosition;

	// Instrument device values
	int instrumentExists{ -1 };
	int instrumentWindow{ -1 };
	int instrumentBypass{ -1 };
	int instrumentPosition{ -1 };
	std::string instrumentName{};
	std::string instrumentPreset{};
	int instrumentParameterCount{ 0 };

	// Equalizer device values
	int eqExists{ -1 };
	int eqWindow{ -1 };
	int eqBypass{ -1 };
	std::vector<std::string> eqBandTypes;

	// Browser values
	std::string devicePresetName{};
	int devicePresetIndex{};
	std::string devicePresetFilename{};

	// NoteRepeat values
	int repeatActive{ 0 };
	double repeatRate{ 1.0 };
	double repeatNoteLength{ 1.0 };
	int repeatMode{ 0 };
	int repeatVelocity{ 1 };

	// Groove
	int swingActive{ 0 };
	double swingAmount{ 0 };


	bool IsActive(std::string processor);
	bool CheckDelay(std::string processor);

	void CollectProjectData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectTransportData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectDeviceData(std::ostringstream& ss, ReaProject* project, MediaTrack* track, const bool& dump);
	void CollectTrackData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectMasterTrackData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectBrowserData(std::ostringstream& ss, MediaTrack* track, const bool& dump);
	void CollectMarkerData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectClipData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectSessionData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectNoteRepeatData(std::ostringstream& ss, ReaProject* project, const bool& dump);
	void CollectGrooveData(std::ostringstream& ss, ReaProject* project, const bool& dump);

	std::string CollectClipNotes(ReaProject* project, MediaItem* item);
	std::string CollectPlayingNotes(ReaProject* project, MediaTrack* track);

	double GetMasterVolume(MediaTrack* master, double position) const noexcept;
	double GetMasterPan(MediaTrack* master, double position) const noexcept;
	int GetMasterMute(MediaTrack* master, double position, int trackState) const noexcept;

	MediaItem_Take* GetMidiTakeAtPlayPosition(ReaProject* project, MediaTrack* track) const noexcept;
	void ReplaceCommaWithDot(std::string& str);
};

#endif /* _DBM_DATACOLLECTOR_H_ */
