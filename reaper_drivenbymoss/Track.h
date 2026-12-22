// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_TRACK_H_
#define _DBM_TRACK_H_

#include <mutex>
#include <string>
#include <vector>
#include <memory>

#include "ReaperUtils.h"
#include "Send.h"


/**
 * Encapsulates Reaper C functions for tracks.
 */
class Track
{
public:
	static const int NAME_LENGTH{ 256 };

	int exists{ 0 };
	int number{ 0 };
	int depth{ 0 };
	std::string name;
	std::string type;
	int isGroupExpanded{ 1 };

	int isSelected{ 0 };
	int mute{ 0 };
	int solo{ 0 };
	int recArmed{ 0 };
	int monitor{ 0 };
	int autoMonitor{ 0 };
	int overdub{ 0 };
	int isActivated{ -1 };
	double inputQuantization{ -1 };

	std::string color;

	double volume{ 0.0 };
	std::string volumeStr;
	bool isVolumeTouch{ false };

	double pan{ 0.0 };
	std::string panStr;
	bool isPanTouch{ false };

	double vu{ 0.0 };
	double vuLeft{ 0.0 };
	double vuRight{ 0.0 };
	double vuHoldLeft{ 0.0 };
	double vuHoldRight{ 0.0 };


	Track() noexcept;

	void CollectData(std::ostringstream& ss, ReaProject* project, MediaTrack* track, int trackIndex, const bool& slowUpdate, const bool& dump);

	std::unique_ptr<Send>& GetSend(const int index);

	/** The name of the extended state which marks a track as deactivated. */
	static constexpr const char* EXT_INACTIVE = "P_EXT:DrivenByMoss_Inactive";
	/** The name of the extended state which stores the MIDI input quantization in 1/1000 of a quarter note. */
	static constexpr const char* EXT_INPUT_QUANTIZATION = "P_EXT:DrivenByMoss_InputQuantization";

	static void SetExtendedState(MediaTrack* track, const char* name, const std::string& value) noexcept;
	static std::string GetExtendedState(MediaTrack* track, const char* name);

	double GetVolume(MediaTrack* track, double position) const noexcept;
	double GetPan(MediaTrack* track, double position) const noexcept;
	int GetMute(MediaTrack* track, double position, int trackState) const noexcept;

private:
	int sendCount{ 0 };
	std::vector<std::unique_ptr<Send>> sends;
	std::mutex sendlock;
};

#endif /* _DBM_TRACK_H_ */
