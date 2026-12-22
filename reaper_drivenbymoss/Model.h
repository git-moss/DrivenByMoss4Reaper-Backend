// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_MODEL_H_
#define _DBM_MODEL_H_

#include <map>
#include <string>
#include <vector>
#include <mutex>

#include "FunctionExecutor.h"
#include "Marker.h"
#include "Track.h"
#include "Parameter.h"


/**
 * Encapsulates the cached status of a Reaper project.
 */
class Model
{
public:
	static const int DEVICE_BANK_SIZE{ 8 };
	static const int MARKER_BANK_SIZE{ 8 };

	double masterVolume{ 0 };
	double masterPan{ 0 };
	bool isMasterVolumeTouch{ false };
	bool isMasterPanTouch{ false };

	int trackCount{ 0 };
	int markerCount{ 0 };
	int sceneCount{ 0 };

	int deviceSelected{ 0 };
	int deviceBankOffset{ 0 };
	int deviceParamCount{ 0 };
	bool deviceExpanded{ false };
	int deviceCount{ 0 };
	int eqParamCount{ 0 };
	int trackFxParamCount{ 0 };
	int masterFxParamCount{ 0 };

	// Counts only the visible tracks, -1 if no track is pinned. Static since it must be kept if the surface (and
	// therefore the model) is re-created when the preferences are closed with OK
	static int pinnedTrackIndex;


	explicit Model(FunctionExecutor& aFunctionExecutor) noexcept;
	Model(const Model&) = delete;
	Model& operator=(const Model&) = delete;
	Model(Model&&) = delete;
	Model& operator=(Model&&) = delete;
	virtual ~Model() = default;


	void AddFunction(std::function<void(void)> f);

	std::unique_ptr<Track>& GetTrack(const int index);
	std::unique_ptr<Marker>& GetMarker(const int index);
	std::unique_ptr<Marker>& GetRegion(const int index);
	std::unique_ptr<Parameter>& GetParameter(const int index);
	std::unique_ptr<Parameter>& GetInstrumentParameter(const int index);
	std::unique_ptr<Parameter>& GetEqParameter(const int index);
	std::unique_ptr<Parameter>& GetTrackFXParameter(const int index);
	std::unique_ptr<Parameter>& GetMasterFXParameter(const int index);

	void SetDump();
	bool ShouldDump();

	MediaTrack* GetDeviceTrack(ReaProject* project) const noexcept;
	int GetDeviceCount(MediaTrack* track) const noexcept;
	int GetDeviceAddress(MediaTrack* track, int position) const noexcept;
	bool IsInDeviceContainer() const noexcept;
	static int GetContainerSize(MediaTrack* track, int address) noexcept;
	static int GetContainerItemAddress(MediaTrack* track, int container, int position) noexcept;
	int GetDeviceSelection() noexcept;
	void SetDeviceSelection(int position) noexcept;
	void SelectDevice(ReaProject* project, MediaTrack* track, int address) noexcept;
	void ResetDeviceSelection() noexcept;
	void FollowDeviceTrack(ReaProject* project) noexcept;
	void FollowFocusedDevice(ReaProject* project, MediaTrack* track, int address) noexcept;
	void EnterDeviceContainer(ReaProject* project) noexcept;
	void LeaveDeviceContainer(ReaProject* project) noexcept;

private:
	void StoreDeviceSelection(MediaTrack* track) noexcept;
	void UpdateDeviceContainer(MediaTrack* track);
	bool ShowDevice(MediaTrack* track, const std::string& deviceID);
	bool FindDevice(MediaTrack* track, const std::string& deviceID, int container);

	FunctionExecutor& functionExecutor;
	// The track to which the device selection belongs
	MediaTrack* deviceTrack{ nullptr };
	std::string deviceTrackID;
	// The address and ID of the container of which the devices are shown, -1 if it is the device chain of the track
	int deviceContainer{ -1 };
	std::string deviceContainerID;
	std::string focusedDeviceID;
	// The IDs of the selected devices, the key is the ID of the track
	std::map<std::string, std::string> selectedDevices;
	std::vector<std::unique_ptr<Track>> tracks;
	std::vector<std::unique_ptr<Marker>> markers;
	std::vector<std::unique_ptr<Marker>> regions;
	std::vector<std::unique_ptr<Parameter>> parameters;
	std::vector<std::unique_ptr<Parameter>> instrumentParameters;
	std::vector<std::unique_ptr<Parameter>> eqParameters;
	std::vector<std::unique_ptr<Parameter>> trackFxParameters;
	std::vector<std::unique_ptr<Parameter>> masterFxParameters;
	std::mutex tracklock;
	std::mutex markerlock;
	std::mutex regionlock;
	std::mutex parameterlock;
	std::mutex dumplock;
	bool dump{ false };
};

#endif /* _DBM_MODEL_H_ */
