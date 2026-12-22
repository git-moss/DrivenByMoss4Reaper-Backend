// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <cstdlib>
#include <cstring>

#include "WrapperGSL.h"
#include "ReaDebug.h"
#include "Model.h"


int Model::pinnedTrackIndex{ -1 };


/**
 * Convert an ID to a string to be able to store and compare it.
 *
 * @param guid The ID, might be null
 * @return The bytes of the ID, empty if there is no ID
 */
static std::string ToString(const GUID* guid)
{
	if (guid == nullptr)
		return {};
	std::string result(sizeof(GUID), '\0');
	std::memcpy(&result.front(), guid, sizeof(GUID));
	return result;
}


/** Devices in a container have an address which starts at this value. */
static constexpr int CONTAINER_ADDRESS{ 0x2000000 };


/**
 * Get a number from the configuration of a device.
 *
 * @param track The track
 * @param address The address of the device
 * @param name The name of the value
 * @return The number or -1 if it is not available
 */
static int GetDeviceConfiguration(MediaTrack* track, int address, const char* name) noexcept
{
	constexpr int LENGTH = 64;
	char buffer[LENGTH] = {};
	DISABLE_WARNING_ARRAY_POINTER_DECAY
	return TrackFX_GetNamedConfigParm(track, address, name, buffer, LENGTH) && buffer[0] != 0 ? std::atoi(buffer) : -1;
}


/**
 * Get the distance between the addresses of the devices in a container.
 *
 * @param track The track
 * @param container The address of the container
 * @return The distance
 */
static int GetContainerStride(MediaTrack* track, int container) noexcept
{
	if (container < CONTAINER_ADDRESS)
		return TrackFX_GetCount(track) + 1;
	const int parent = GetDeviceConfiguration(track, container, "parent_container");
	return parent < 0 ? 0 : GetContainerStride(track, parent) * (Model::GetContainerSize(track, parent) + 1);
}


/**
 * Constructor.
 */
Model::Model(FunctionExecutor& aFunctionExecutor) noexcept :
	functionExecutor(aFunctionExecutor)
{
	// Intentionally empty
}

void Model::SetDump()
{
	const std::lock_guard<std::mutex> lock(this->dumplock);
	this->dump = true;
}

bool Model::ShouldDump()
{
	const std::lock_guard<std::mutex> lock(this->dumplock);

	bool d{ false };
	if (this->dump)
	{
		this->dump = false;
		d = true;
	}
	return d;
}

void Model::AddFunction(std::function<void(void)> f)
{
	try
	{
		functionExecutor.AddFunction(f);
	}
	catch (const std::exception& ex)
	{
		ReaDebug::Log("Could not add function. Cause: ");
		ReaDebug::Log(ex.what());
		ReaDebug::Log("\n");
	}
	catch (const std::string& ex)
	{
		ReaDebug::Log("Could not add function. Cause: " + ex + "\n");
	}
	catch (...)
	{
		ReaDebug::Log("Could not add function.\n");
	}
};


/**
 * Get a track.
 *
 * @param index The index of the track.
 * @return The track, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Track>& Model::GetTrack(const int index)
{
	const std::lock_guard<std::mutex> lock(this->tracklock);

	const int diff = index - gsl::narrow_cast<int> (this->tracks.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->tracks.push_back(std::make_unique<Track>());
	}
	return this->tracks.at(index);
}


/**
 * Get a marker.
 *
 * @param index The index of the marker.
 * @return The marker, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Marker>& Model::GetMarker(const int index)
{
	const std::lock_guard<std::mutex> lock(this->markerlock);

	const int diff = index - gsl::narrow_cast<int> (this->markers.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->markers.push_back(std::make_unique<Marker>());
	}
	return this->markers.at(index);
}


/**
 * Get a region.
 *
 * @param index The index of the region.
 * @return The region, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Marker>& Model::GetRegion(const int index)
{
	const std::lock_guard<std::mutex> lock(this->regionlock);

	const int diff = index - gsl::narrow_cast<int> (this->regions.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->regions.push_back(std::make_unique<Marker>());
	}
	return this->regions.at(index);
}


/**
 * Get a parameter.
 *
 * @param index The index of the parameter
 * @return The parameter, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Parameter>& Model::GetParameter(const int index)
{
	const std::lock_guard<std::mutex> lock(this->parameterlock);

	const int diff = index - gsl::narrow_cast<int> (this->parameters.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->parameters.push_back(std::make_unique <Parameter>("/device/param/", index));
	}
	return this->parameters.at(index);
}


/**
 * Get an instrument parameter.
 *
 * @param index The index of the parameter
 * @return The parameter, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Parameter>& Model::GetInstrumentParameter(const int index)
{
	const std::lock_guard<std::mutex> lock(this->parameterlock);

	const int diff = index - gsl::narrow_cast<int> (this->instrumentParameters.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->instrumentParameters.push_back(std::make_unique <Parameter>("/primary/param/", index));
	}
	return this->instrumentParameters.at(index);
}


/**
 * Get an equalizer parameter.
 *
 * @param index The index of the parameter
 * @return The parameter, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Parameter>& Model::GetEqParameter(const int index)
{
	const std::lock_guard<std::mutex> lock(this->parameterlock);

	const int diff = index - gsl::narrow_cast<int> (this->eqParameters.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->eqParameters.push_back(std::make_unique <Parameter>("/eq/param/", index));
	}
	return this->eqParameters.at(index);
}


/**
 * Get a track FX parameter.
 *
 * @param index The index of the parameter
 * @return The parameter, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Parameter>& Model::GetTrackFXParameter(const int index)
{
	const std::lock_guard<std::mutex> lock(this->parameterlock);

	const int diff = index - gsl::narrow_cast<int> (this->trackFxParameters.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->trackFxParameters.push_back(std::make_unique <Parameter>("/track/fx/param/", index));
	}
	return this->trackFxParameters.at(index);
}


/**
 * Get a master track FX parameter.
 *
 * @param index The index of the parameter
 * @return The parameter, if none exists at the index a new instance is created automatically
 */
std::unique_ptr<Parameter>& Model::GetMasterFXParameter(const int index)
{
	const std::lock_guard<std::mutex> lock(this->parameterlock);

	const int diff = index - gsl::narrow_cast<int> (this->masterFxParameters.size()) + 1;
	if (diff > 0)
	{
		for (int i = 0; i < diff; i++)
			this->masterFxParameters.push_back(std::make_unique <Parameter>("/master/fx/param/", index));
	}
	return this->masterFxParameters.at(index);
}


/**
 * Get the track of which the devices are shown on the controller. This is the pinned track, if any.
 * Otherwise the selected track.
 *
 * @param project The current Reaper project
 * @return The track or null if no track is pinned or selected
 */
MediaTrack* Model::GetDeviceTrack(ReaProject* project) const noexcept
{
	const int trackIndex = ReaperUtils::GetTrackIndex(project, this->pinnedTrackIndex);
	return trackIndex >= 0 ? ::GetTrack(project, trackIndex) : GetSelectedTrack2(project, 0, true);
}


/**
 * Get the index of the device which is selected on the controller.
 */
int Model::GetDeviceSelection() noexcept
{
	return this->deviceBankOffset + this->deviceSelected;
}


/**
 * Select the first device. In contrast to SetDeviceSelection this does not open the window of the device.
 */
void Model::ResetDeviceSelection() noexcept
{
	this->deviceSelected = 0;
	this->deviceBankOffset = 0;
}


/**
 * Set the selected device on the pinned or selected track, if any.
 *
 * @param position The position of the device to select
 */
void Model::SetDeviceSelection(int position) noexcept
{
	MediaTrack* track = this->GetDeviceTrack(ReaperUtils::GetProject());
	if (track == nullptr)
	{
		this->deviceSelected = -1;
		this->deviceBankOffset = 0;
		return;
	}

	const int numDevice = this->GetDeviceCount(track);

	const int pos = (std::min)((std::max)(0, position), numDevice - 1);
	this->deviceSelected = pos % this->DEVICE_BANK_SIZE;
	if (this->deviceSelected < 0)
	{
		this->deviceBankOffset = 0;
		return;
	}

	this->deviceBankOffset = static_cast<int>(std::floor(pos / this->DEVICE_BANK_SIZE) * this->DEVICE_BANK_SIZE);
	this->StoreDeviceSelection(track);
	
	const int address = this->GetDeviceAddress(track, pos);
	if (this->deviceExpanded)
	{
		const int effectVisibleInChain = TrackFX_GetChainVisible(track);
		if (effectVisibleInChain != -1 && effectVisibleInChain != address)
			TrackFX_SetOpen(track, address, true);
	}
	else
	{
		if (!TrackFX_GetOpen(track, address))
			TrackFX_SetOpen(track, address, true);
	}
}


/**
 * Must be called before the device selection is used. If a different track was selected or pinned, select the
 * device which was last selected on that track. This is the first device if there is none or if it was removed.
 * Does not open the window of the device.
 *
 * @param project The current Reaper project
 */
void Model::FollowDeviceTrack(ReaProject* project) noexcept
{
	MediaTrack* track = this->GetDeviceTrack(project);
	if (track == nullptr)
	{
		this->deviceTrack = nullptr;
		this->deviceContainer = -1;
		this->deviceContainerID.clear();
		return;
	}

	try
	{
		const std::string trackID = ToString(GetTrackGUID(track));
		if (track == this->deviceTrack && trackID == this->deviceTrackID)
		{
			// Devices might have been added, moved or removed
			this->UpdateDeviceContainer(track);
			this->StoreDeviceSelection(track);
			return;
		}

		this->deviceTrack = track;
		this->deviceTrackID = trackID;
		this->deviceContainer = -1;
		this->deviceContainerID.clear();
		this->ResetDeviceSelection();

		const auto selectedDevice = this->selectedDevices.find(trackID);
		if (selectedDevice != this->selectedDevices.end())
			this->ShowDevice(track, selectedDevice->second);
	}
	catch (...)
	{
		// Out of memory
	}
}


/**
 * Remember the device which is currently selected on the given track.
 *
 * @param track The track
 */
void Model::StoreDeviceSelection(MediaTrack* track) noexcept
{
	const int position = this->GetDeviceSelection();
	if (track != this->deviceTrack || position < 0 || position >= this->GetDeviceCount(track))
		return;

	try
	{
		this->selectedDevices[this->deviceTrackID] = ToString(TrackFX_GetFXGUID(track, this->GetDeviceAddress(track, position)));
	}
	catch (...)
	{
		// Out of memory
	}
}


/**
 * Select a device on the given track. If the devices of a different track are shown on the controller, it gets
 * selected as soon as the given track is selected.
 *
 * @param project The current Reaper project
 * @param track The track
 * @param address The address of the device to select, it might be in a container
 */
void Model::SelectDevice(ReaProject* project, MediaTrack* track, int address) noexcept
{
	try
	{
		const std::string deviceID = ToString(TrackFX_GetFXGUID(track, address));
		if (deviceID.empty())
			return;

		this->FollowDeviceTrack(project);
		if (track != this->deviceTrack)
			this->selectedDevices[ToString(GetTrackGUID(track))] = deviceID;
		else if (this->ShowDevice(track, deviceID))
			this->SetDeviceSelection(this->GetDeviceSelection());
	}
	catch (...)
	{
		// Out of memory
	}
}


/**
 * Select the device which has the focus in Reaper.
 *
 * @param project The current Reaper project
 * @param track The pinned or selected track
 * @param address The address of the device which has the focus, -1 if there is none
 */
void Model::FollowFocusedDevice(ReaProject* project, MediaTrack* track, int address) noexcept
{
	try
	{
		const std::string deviceID = ToString(address < 0 ? nullptr : TrackFX_GetFXGUID(track, address));
		const bool hasChanged = deviceID != this->focusedDeviceID;
		this->focusedDeviceID = deviceID;
		if (deviceID.empty() || address == this->GetDeviceAddress(track, this->GetDeviceSelection()))
			return;
		// The focus might stay on a device when a container is entered or left with a controller
		if (!hasChanged && (address >= CONTAINER_ADDRESS || this->IsInDeviceContainer()))
			return;
		this->SelectDevice(project, track, address);
	}
	catch (...)
	{
		// Out of memory
	}
}


/**
 * Get the number of devices in the device chain or container which is shown on the controller.
 *
 * @param track The pinned or selected track, might be null
 * @return The number of devices
 */
int Model::GetDeviceCount(MediaTrack* track) const noexcept
{
	return track != nullptr && this->IsInDeviceContainer() ? (std::max)(0, GetContainerSize(track, this->deviceContainer)) : TrackFX_GetCount(track);
}


/**
 * Get the address of a device in the device chain or container which is shown on the controller. The address is
 * needed for all functions of Reaper.
 *
 * @param track The pinned or selected track
 * @param position The position of the device, can also be the position after the last device to insert a new one
 * @return The address or -1 if there is no such position
 */
int Model::GetDeviceAddress(MediaTrack* track, int position) const noexcept
{
	if (position < 0 || position > this->GetDeviceCount(track))
		return -1;
	return this->IsInDeviceContainer() ? GetContainerItemAddress(track, this->deviceContainer, position) : position;
}


/**
 * Test if the devices of a container are shown on the controller.
 *
 * @return True if it is a container, false if it is the device chain of the track
 */
bool Model::IsInDeviceContainer() const noexcept
{
	return this->deviceContainer >= 0;
}


/**
 * Get the number of devices in a container.
 *
 * @param track The track
 * @param address The address of the device
 * @return The number of devices, -1 if the device is not a container
 */
int Model::GetContainerSize(MediaTrack* track, int address) noexcept
{
	constexpr int LENGTH = 64;
	char buffer[LENGTH] = {};
	DISABLE_WARNING_ARRAY_POINTER_DECAY
	if (address < 0 || !TrackFX_GetNamedConfigParm(track, address, "fx_type", buffer, LENGTH) || std::strcmp(buffer, "Container") != 0)
		return -1;
	return (std::max)(0, GetDeviceConfiguration(track, address, "container_count"));
}


/**
 * Get the address of a device in a container.
 *
 * @param track The track
 * @param container The address of the container
 * @param position The position in the container, can also be the position after the last device
 * @return The address
 */
int Model::GetContainerItemAddress(MediaTrack* track, int container, int position) noexcept
{
	// The index of the container is 1-based
	const int containerAddress = container < CONTAINER_ADDRESS ? CONTAINER_ADDRESS + container + 1 : container;
	return containerAddress + (position + 1) * GetContainerStride(track, container);
}


/**
 * Show the devices of the selected container and select its first device. Does nothing if the selected device is
 * not a container or if the container is empty.
 *
 * @param project The current Reaper project
 */
void Model::EnterDeviceContainer(ReaProject* project) noexcept
{
	this->FollowDeviceTrack(project);
	if (this->deviceTrack == nullptr)
		return;
	const int container = this->GetDeviceAddress(this->deviceTrack, this->GetDeviceSelection());
	if (GetContainerSize(this->deviceTrack, container) > 0)
		this->SelectDevice(project, this->deviceTrack, GetContainerItemAddress(this->deviceTrack, container, 0));
}


/**
 * Show the device chain which contains the current container and select the container. Does nothing if no
 * container is shown.
 *
 * @param project The current Reaper project
 */
void Model::LeaveDeviceContainer(ReaProject* project) noexcept
{
	this->FollowDeviceTrack(project);
	if (this->IsInDeviceContainer())
		this->SelectDevice(project, this->deviceTrack, this->deviceContainer);
}


/**
 * The address of a container changes if devices are added, moved or removed. Leaves the container if it was
 * removed or if it is empty.
 *
 * @param track The pinned or selected track
 */
void Model::UpdateDeviceContainer(MediaTrack* track)
{
	if (!this->IsInDeviceContainer())
		return;

	if (ToString(TrackFX_GetFXGUID(track, this->deviceContainer)) != this->deviceContainerID)
	{
		const std::string containerID = this->deviceContainerID;
		const int position = this->GetDeviceSelection();
		if (!this->ShowDevice(track, containerID))
		{
			this->deviceContainer = -1;
			this->deviceContainerID.clear();
			this->ResetDeviceSelection();
			return;
		}
		// The container is now selected, show its devices again
		this->deviceContainer = this->GetDeviceAddress(track, this->GetDeviceSelection());
		this->deviceContainerID = containerID;
		this->deviceSelected = position % this->DEVICE_BANK_SIZE;
		this->deviceBankOffset = position - this->deviceSelected;
	}

	if (this->GetDeviceCount(track) == 0)
		this->ShowDevice(track, std::string(this->deviceContainerID));
}


/**
 * Show the device chain or container which contains the given device and select the device. Does not open the
 * window of the device.
 *
 * @param track The pinned or selected track
 * @param deviceID The ID of the device
 * @return True if the device exists
 */
bool Model::ShowDevice(MediaTrack* track, const std::string& deviceID)
{
	return !deviceID.empty() && this->FindDevice(track, deviceID, -1);
}


/**
 * Search a device in a container and all containers which it contains. Shows and selects the device if found.
 *
 * @param track The track
 * @param deviceID The ID of the device
 * @param container The address of the container, -1 to search the device chain of the track
 * @return True if found
 */
bool Model::FindDevice(MediaTrack* track, const std::string& deviceID, int container)
{
	const int numDevice = container < 0 ? TrackFX_GetCount(track) : GetContainerSize(track, container);
	for (int position = 0; position < numDevice; position++)
	{
		const int address = container < 0 ? position : GetContainerItemAddress(track, container, position);
		if (ToString(TrackFX_GetFXGUID(track, address)) == deviceID)
		{
			this->deviceContainerID = container < 0 ? std::string() : ToString(TrackFX_GetFXGUID(track, container));
			this->deviceContainer = container;
			this->deviceSelected = position % this->DEVICE_BANK_SIZE;
			this->deviceBankOffset = position - this->deviceSelected;
			return true;
		}
		if (GetContainerSize(track, address) > 0 && this->FindDevice(track, deviceID, address))
			return true;
	}
	return false;
}
