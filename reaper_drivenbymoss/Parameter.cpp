// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <cstring>

#include "CodeAnalysis.h"
#include "Collectors.h"
#include "Parameter.h"


/**
 * Constructor.
 *
 * @param prefixPath The start path to use for the OSC identificer
 * @param index The index of the parameter
 */
Parameter::Parameter(const char* prefixPath, const int index) noexcept : parameterIndex(index)
{
	try
	{
		std::ostringstream das;
		DISABLE_WARNING_CAN_THROW
		das << prefixPath << index << "/";
		const std::string paramAddress = das.str();

		this->addressName = paramAddress + "name";
		this->addressValue = paramAddress + "value";
		this->addressValueStr = paramAddress + "value/str";
		this->addressNumberOfSteps = paramAddress + "steps";
	}
	catch (const std::exception& ex)
	{
		ReaDebug() << "Could not create parameter addresses: " << ex.what();
	}
}


/**
 * Collect the (changed) parameter data.
 *
 * @param ss The stream where to append the formatted data
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameters belong
 * @param deviceID The unique ID of the device, might be null
 * @param slowUpdate If true, also update the name and the number of steps
 * @param dump If true all data is collected not only the changed one since the last call
 */
void Parameter::CollectData(std::ostringstream& ss, MediaTrack* track, const int& deviceIndex, const GUID* deviceID, const bool& slowUpdate, const bool& dump)
{
	CollectData(ss, track, deviceIndex, this->parameterIndex, deviceID, slowUpdate, dump);
}


/**
 * Collect the (changed) parameter data.
 *
 * @param ss The stream where to append the formatted data
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameters belong
 * @param paramIndex The index of the parameter
 * @param deviceID The unique ID of the device, might be null
 * @param slowUpdate If true, also update the name and the number of steps
 * @param dump If true all data is collected not only the changed one since the last call
 */
void Parameter::CollectData(std::ostringstream& ss, MediaTrack* track, const int& deviceIndex, const int& paramIndex, const GUID* deviceID, const bool& slowUpdate, const bool& dump)
{
	constexpr int LENGTH = 60;

	// Is this a different parameter than on the last call, e.g. because another device was selected?
	const GUID newDeviceID = deviceID == nullptr ? GUID{} : *deviceID;
	bool parameterHasChanged = this->currentTrack != track || this->currentDeviceIndex != deviceIndex || this->currentParamIndex != paramIndex || std::memcmp(&this->currentDeviceID, &newDeviceID, sizeof(GUID)) != 0;
	this->currentTrack = track;
	this->currentDeviceIndex = deviceIndex;
	this->currentDeviceID = newDeviceID;
	this->currentParamIndex = paramIndex;

	// These are rarely changing, reading them on each update is expensive for devices with many parameters
	if (parameterHasChanged || slowUpdate || dump)
	{
		char nameBuf[LENGTH] = {};
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		const std::string newName{ TrackFX_GetParamName(track, deviceIndex, paramIndex, nameBuf, LENGTH) ? nameBuf : "" };
		if (this->name != newName)
			parameterHasChanged = true;
		this->name = Collectors::CollectStringValue(ss, this->addressName, this->name, newName, dump);

		bool isToggle{ false };
		const bool hasSteps = TrackFX_GetParameterStepSizes(track, deviceIndex, paramIndex, nullptr, nullptr, nullptr, &isToggle);
		const int numSteps = hasSteps && isToggle ? 2 : -1;
		this->numberOfSteps = Collectors::CollectIntValue(ss, this->addressNumberOfSteps, this->numberOfSteps, numSteps, dump);
	}

	// Note: this seems to already respect the envelope!
	const double paramValue = TrackFX_GetParamNormalized(track, deviceIndex, paramIndex);
	const bool valueHasChanged = !ReaperUtils::areEqual(this->value , paramValue);
	this->value = Collectors::CollectDoubleValue(ss, this->addressValue, this->value, paramValue, dump);

	if (dump || valueHasChanged || parameterHasChanged)
	{
		const double realValue = TrackFX_GetParam(track, deviceIndex, paramIndex, nullptr, nullptr);
		char valueBuf[LENGTH] = {};
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		const std::string newValue{ TrackFX_FormatParamValue(track, deviceIndex, paramIndex, realValue, valueBuf, LENGTH) ? valueBuf : "" };
		this->valueStr = Collectors::CollectStringValue(ss, this->addressValueStr, this->valueStr, newValue, dump);
	}
}


/**
 * Sets all attributes back to their initial (empty) values.
 *
 * @param ss The stream where to append the formatted data
 * @param dump If true all data is collected not only the changed one since the last call
 */
void Parameter::ClearData(std::ostringstream& ss, const bool& dump)
{
	this->name = Collectors::CollectStringValue(ss, this->addressName, this->name, "", dump);
	this->value = Collectors::CollectDoubleValue(ss, this->addressValue, this->value, 0.0, dump);
	this->valueStr = Collectors::CollectStringValue(ss, this->addressValueStr, this->valueStr, "", dump);
	this->numberOfSteps = Collectors::CollectIntValue(ss, this->addressNumberOfSteps, this->numberOfSteps, -1, dump);
}
