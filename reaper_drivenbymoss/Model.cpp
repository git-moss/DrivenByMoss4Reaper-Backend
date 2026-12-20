// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include "WrapperGSL.h"
#include "ReaDebug.h"
#include "Model.h"


int Model::pinnedTrackIndex{ -1 };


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

	const int numDevice = TrackFX_GetCount(track);

	const int pos = (std::min)((std::max)(0, position), numDevice - 1);
	this->deviceSelected = pos % this->DEVICE_BANK_SIZE;
	if (this->deviceSelected < 0)
	{
		this->deviceBankOffset = 0;
		return;
	}

	this->deviceBankOffset = static_cast<int>(std::floor(pos / this->DEVICE_BANK_SIZE) * this->DEVICE_BANK_SIZE);
	
	if (this->deviceExpanded)
	{
		const int effectVisibleInChain = TrackFX_GetChainVisible(track);
		if (effectVisibleInChain != -1 && effectVisibleInChain != pos)
			TrackFX_SetOpen(track, pos, true);
	}
	else
	{
		if (!TrackFX_GetOpen(track, pos))
			TrackFX_SetOpen(track, pos, true);
	}
}
