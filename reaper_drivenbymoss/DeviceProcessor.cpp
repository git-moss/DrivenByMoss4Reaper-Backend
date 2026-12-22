// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <sstream>

#include "DeviceProcessor.h"
#include "ReaperUtils.h"
#include "StringUtils.h"


/**
 * Constructor.
 *
 * @param aModel The model
 */
DeviceProcessor::DeviceProcessor(Model& aModel) : OscProcessor(aModel)
{
	// Intentionally empty
}


/**
 * Get the address of the device which is changed by the commands.
 *
 * @param track The track which contains the device
 * @return The address, negative if there is no device
 */
int DeviceProcessor::GetSelectedDeviceAddress(MediaTrack* track) noexcept
{
	return this->model.GetDeviceAddress(track, this->model.GetDeviceSelection());
}


/** {@inheritDoc} */
int InstrumentDeviceProcessor::GetSelectedDeviceAddress(MediaTrack* track) noexcept
{
	return TrackFX_GetInstrument(track);
}


/** {@inheritDoc} */
void DeviceProcessor::Process(std::deque<std::string>& path) noexcept
{
	if (path.empty())
		return;
	const char* part = SafeGet(path, 0);

	ReaProject* project = ReaperUtils::GetProject();
	this->model.FollowDeviceTrack(project);
	int devicePosition = this->model.GetDeviceSelection();

	if (std::strcmp(part, "page") == 0)
	{
		part = SafeGet(path, 1);
		if (std::strcmp(part, "+") == 0)
		{
			devicePosition += this->model.DEVICE_BANK_SIZE;
		}
		else if (std::strcmp(part, "-") == 0)
		{
			devicePosition -= this->model.DEVICE_BANK_SIZE;
		}
		this->model.SetDeviceSelection(devicePosition);
		return;
	}

	if (std::strcmp(part, "+") == 0)
	{
		this->model.SetDeviceSelection(devicePosition + 1);
		return;
	}

	if (std::strcmp(part, "-") == 0)
	{
		this->model.SetDeviceSelection(devicePosition - 1);
		return;
	}

	if (std::strcmp(part, "container") == 0)
	{
		if (std::strcmp(SafeGet(path, 1), "enter") == 0)
			this->model.EnterDeviceContainer(project);
		else if (std::strcmp(SafeGet(path, 1), "leave") == 0)
			this->model.LeaveDeviceContainer(project);
		return;
	}

	MediaTrack* track = this->model.GetDeviceTrack(project);
	if (track == nullptr)
		return;

	const int fx = atoi(part) - 1;
	const int count = this->model.GetDeviceCount(track);
	if (fx < 0 || fx >= count)
		return;
	const int address = this->model.GetDeviceAddress(track, fx);

	const char* cmd = SafeGet(path, 1);

	if (std::strcmp(cmd, "remove") == 0)
	{
		PreventUIRefresh(1);
		Undo_BeginBlock2(project);
		TrackFX_Delete(track, address);
		// Make sure a device is selected
		const int max = this->model.GetDeviceCount(track);
		this->model.SetDeviceSelection(fx < max ? devicePosition : max - 1);
		Undo_EndBlock2(project, "Delete device", UNDO_STATE_FX);
		PreventUIRefresh(-1);
		return;
	}

	if (std::strcmp(cmd, "duplicate") == 0)
	{
		TrackFX_CopyToTrack(track, address, track, this->model.GetDeviceAddress(track, fx + 1), false);
		return;
	}

	if (std::strcmp(cmd, "movePrev") == 0)
	{
		if (fx > 0)
		{
			TrackFX_CopyToTrack(track, address, track, this->model.GetDeviceAddress(track, fx - 1), true);
			// Keep the moved device selected
			this->model.SetDeviceSelection(fx - 1);
		}
		return;
	}

	if (std::strcmp(cmd, "moveNext") == 0)
	{
		if (fx + 1 < count)
		{
			TrackFX_CopyToTrack(track, address, track, this->model.GetDeviceAddress(track, fx + 1), true);
			// Keep the moved device selected
			this->model.SetDeviceSelection(fx + 1);
		}
		return;
	}
}


/** {@inheritDoc} */
void DeviceProcessor::Process(std::deque<std::string>& path, int value) noexcept
{
	if (path.empty())
		return;
	const char* part = SafeGet(path, 0);

	ReaProject* project = ReaperUtils::GetProject();
	this->model.FollowDeviceTrack(project);
	MediaTrack* track = this->model.GetDeviceTrack(project);
	if (track == nullptr)
		return;

	if (std::strcmp(part, "selected") == 0)
	{
		const int fxSel = value - 1;
		if (fxSel >= 0 && fxSel < this->model.GetDeviceCount(track))
			this->model.SetDeviceSelection(this->model.deviceBankOffset + fxSel);
		return;
	}

	if (std::strcmp(part, "page") == 0)
	{
		part = SafeGet(path, 1);
		if (std::strcmp(part, "selected") == 0)
			this->model.SetDeviceSelection(this->model.deviceBankOffset + (value - 1) * this->model.DEVICE_BANK_SIZE);
		return;
	}

	const int deviceAddress = this->GetSelectedDeviceAddress(track);

	if (std::strcmp(part, "preset") == 0)
	{
		TrackFX_SetPresetByIndex(track, deviceAddress, value);
		return;
	}

	if (std::strcmp(part, "bypass") == 0)
	{
		if (deviceAddress >= 0)
			TrackFX_SetEnabled(track, deviceAddress, value > 0 ? 0 : 1);
		return;
	}

	if (std::strcmp(part, "window") == 0)
	{
		if (deviceAddress < 0)
			return;
		const bool open = value > 0;
		TrackFX_SetOpen(track, deviceAddress, open);
		return;
	}

	if (std::strcmp(part, "expand") == 0)
	{
		if (deviceAddress < 0)
			return;
		this->model.deviceExpanded = value > 0;
		const bool isHidden = TrackFX_GetChainVisible(track) == -1;
		if (this->model.deviceExpanded != isHidden)
			TrackFX_Show(track, deviceAddress, this->model.deviceExpanded ? 1 : 3);
		return;
	}

	if (std::strcmp(part, "param") == 0)
	{
		Process(path, static_cast<double> (value));
		return;
	}

	const int fx = atoi(part) - 1;

	const char* cmd = SafeGet(path, 1);
	if (std::strcmp(cmd, "bypass") == 0)
	{
		const int address = this->model.GetDeviceAddress(track, fx);
		if (address >= 0)
			TrackFX_SetEnabled(track, address, value > 0 ? 0 : 1);
		return;
	}
}


/** {@inheritDoc} */
void DeviceProcessor::Process(std::deque<std::string>& path, double value) noexcept
{
	if (path.empty())
		return;
	const char* part = SafeGet(path, 0);

	ReaProject* project = ReaperUtils::GetProject();
	this->model.FollowDeviceTrack(project);
	MediaTrack* track = this->model.GetDeviceTrack(project);
	if (track == nullptr)
		return;

	if (std::strcmp(part, "param") == 0 && std::strcmp(SafeGet(path, 2), "value") == 0)
	{
		const int deviceAddress = this->GetSelectedDeviceAddress(track);
		const int paramNo = atoi(SafeGet(path, 1));
		PreventUIRefresh(1);
		Parameter::SetValue(track, deviceAddress, paramNo, value);
		PreventUIRefresh(-1);
		return;
	}

	// The knob was released
	if (std::strcmp(part, "param") == 0 && std::strcmp(SafeGet(path, 2), "touch") == 0 && value <= 0)
		TrackFX_EndParamEdit(track, this->GetSelectedDeviceAddress(track), atoi(SafeGet(path, 1)));
}


/** {@inheritDoc} */
void DeviceProcessor::Process(std::deque<std::string>& path, const std::string& value) noexcept
{
	if (path.empty())
		return;
	const char* part = SafeGet(path, 0);

	ReaProject* project = ReaperUtils::GetProject();
	this->model.FollowDeviceTrack(project);
	MediaTrack* track = this->model.GetDeviceTrack(project);
	if (track == nullptr)
		return;

	if (std::strcmp(part, "add") == 0)
	{
		const char* deviceName = value.c_str();
		
		try
		{
			const int insert = atoi(SafeGet(path, 1));
			if (this->model.IsInDeviceContainer())
			{
				AddDeviceToContainer(project, track, this->model.GetDeviceAddress(track, insert), deviceName);
				return;
			}

			const int position = TrackFX_AddByName(track, deviceName, false, -1);
			if (position < 0)
				return;
			TrackFX_CopyToTrack(track, position, track, insert, true);
			this->model.SelectDevice(project, track, insert);
		}
		catch (...)
		{
			return;
		}
		return;
	}

	// Add the device to the end of the selected container
	if (std::strcmp(part, "container") == 0 && std::strcmp(SafeGet(path, 1), "add") == 0)
	{
		const int container = this->model.GetDeviceAddress(track, this->model.GetDeviceSelection());
		const int size = Model::GetContainerSize(track, container);
		if (size >= 0)
			AddDeviceToContainer(project, track, Model::GetContainerItemAddress(track, container, size), value.c_str());
	}
}


/**
 * Add a device to a container and select it.
 *
 * @param project The Reaper project
 * @param track The track
 * @param address The address in the container at which to insert the device
 * @param deviceName The creation name of the device
 */
void DeviceProcessor::AddDeviceToContainer(ReaProject* project, MediaTrack* track, int address, const char* deviceName) noexcept
{
	if (address < 0)
		return;
	// -1000 is the first insert position
	if (TrackFX_AddByName(track, deviceName, false, -1000 - address) >= 0)
		this->model.SelectDevice(project, track, address);
}
