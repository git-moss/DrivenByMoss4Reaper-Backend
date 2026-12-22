// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <algorithm>
#include <cstdio>
#include <cstdlib>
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
		this->addressModulated = paramAddress + "modulated";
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
 * @param slowUpdate If true, also update the name, the number of steps and if the parameter is modulated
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
 * @param slowUpdate If true, also update the name, the number of steps and if the parameter is modulated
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

		this->isModulated = IsModulated(track, deviceIndex, paramIndex);
	}

	// Note: this seems to already respect the envelope!
	double paramValue = TrackFX_GetParamNormalized(track, deviceIndex, paramIndex);
	double baseValue{ 0 };
	double newModulatedValue{ -1.0 };
	if (this->isModulated)
	{
		// The value of the parameter is already modulated
		newModulatedValue = paramValue;
		baseValue = GetBaseValue(track, deviceIndex, paramIndex);
		paramValue = NormalizeValue(track, deviceIndex, paramIndex, baseValue);
	}
	this->modulatedValue = Collectors::CollectDoubleValue(ss, this->addressModulated, this->modulatedValue, newModulatedValue, dump);
	const bool valueHasChanged = !ReaperUtils::areEqual(this->value , paramValue);
	this->value = Collectors::CollectDoubleValue(ss, this->addressValue, this->value, paramValue, dump);

	if (dump || valueHasChanged || parameterHasChanged)
	{
		const double realValue = this->isModulated ? baseValue : TrackFX_GetParam(track, deviceIndex, paramIndex, nullptr, nullptr);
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
	this->modulatedValue = Collectors::CollectDoubleValue(ss, this->addressModulated, this->modulatedValue, -1.0, dump);
	this->numberOfSteps = Collectors::CollectIntValue(ss, this->addressNumberOfSteps, this->numberOfSteps, -1, dump);
}


/**
 * Get a value of the parameter modulation.
 *
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameter belongs
 * @param paramIndex The index of the parameter
 * @param name The name of the value
 * @param value Returns the value
 * @return True if the value is available
 */
static bool GetModulationValue(MediaTrack* track, int deviceIndex, int paramIndex, const char* name, double& value) noexcept
{
	constexpr int LENGTH = 64;
	char command[LENGTH] = {};
	char buffer[LENGTH] = {};
	DISABLE_WARNING_ARRAY_POINTER_DECAY
	std::snprintf(command, LENGTH, "param.%d.%s", paramIndex, name);
	if (!TrackFX_GetNamedConfigParm(track, deviceIndex, command, buffer, LENGTH) || buffer[0] == 0)
		return false;
	value = std::atof(buffer);
	return true;
}


/**
 * Test if a parameter is currently modulated by a LFO, an audio signal or another parameter.
 *
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameter belongs
 * @param paramIndex The index of the parameter
 * @return True if modulated
 */
bool Parameter::IsModulated(MediaTrack* track, int deviceIndex, int paramIndex) noexcept
{
	double value{ 0 };
	if (!GetModulationValue(track, deviceIndex, paramIndex, "mod.active", value) || value <= 0)
		return false;
	for (const char* name : { "lfo.active", "acs.active", "plink.active" })
	{
		if (GetModulationValue(track, deviceIndex, paramIndex, name, value) && value > 0)
			return true;
	}
	return false;
}


/**
 * Set the value of a parameter. If the parameter is modulated, its base value is changed.
 *
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameter belongs
 * @param paramIndex The index of the parameter
 * @param value The normalized value
 */
void Parameter::SetValue(MediaTrack* track, int deviceIndex, int paramIndex, double value) noexcept
{
	// Also necessary for a modulated parameter to write automation
	TrackFX_SetParamNormalized(track, deviceIndex, paramIndex, value);
	if (!IsModulated(track, deviceIndex, paramIndex))
		return;

	constexpr int LENGTH = 64;
	char command[LENGTH] = {};
	char buffer[LENGTH] = {};
	DISABLE_WARNING_ARRAY_POINTER_DECAY
	std::snprintf(command, LENGTH, "param.%d.mod.baseline", paramIndex);
	std::snprintf(buffer, LENGTH, "%.10f", DenormalizeValue(track, deviceIndex, paramIndex, value));
	TrackFX_SetNamedConfigParm(track, deviceIndex, command, buffer);
}


/**
 * Get the value of a modulated parameter without the modulation. This is the value of the envelope, if there is
 * an active one.
 *
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameter belongs
 * @param paramIndex The index of the parameter
 * @return The value, not normalized
 */
double Parameter::GetBaseValue(MediaTrack* track, int deviceIndex, int paramIndex) noexcept
{
	constexpr int BYPASS_ALL_AUTOMATION = 5;
	TrackEnvelope* envelope = GetGlobalAutomationOverride() == BYPASS_ALL_AUTOMATION ? nullptr : GetFXEnvelope(track, deviceIndex, paramIndex, false);
	if (envelope != nullptr)
	{
		char active[16] = {};
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		if (GetSetEnvelopeInfo_String(envelope, "ACTIVE", active, false) && active[0] == '1')
			return ReaperUtils::GetEnvelopeValueAtPosition(envelope, ReaperUtils::GetCursorPosition(ReaperUtils::GetProject()));
	}

	double value{ 0 };
	if (GetModulationValue(track, deviceIndex, paramIndex, "mod.baseline", value))
		return value;
	return TrackFX_GetParam(track, deviceIndex, paramIndex, nullptr, nullptr);
}


/**
 * Normalize the value of a parameter.
 *
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameter belongs
 * @param paramIndex The index of the parameter
 * @param value The value to normalize
 * @return The value in the range of [0..1]
 */
double Parameter::NormalizeValue(MediaTrack* track, int deviceIndex, int paramIndex, double value) noexcept
{
	double minimum{ 0 };
	double maximum{ 1 };
	double middle{ 0.5 };
	TrackFX_GetParamEx(track, deviceIndex, paramIndex, &minimum, &maximum, &middle);
	if (maximum <= minimum)
		return 0;

	// The middle value is at the normalized value 0.5
	double result = (value - minimum) / (maximum - minimum);
	if (middle > minimum && middle < maximum)
		result = value < middle ? 0.5 * (value - minimum) / (middle - minimum) : 0.5 + 0.5 * (value - middle) / (maximum - middle);
	return (std::min)((std::max)(0.0, result), 1.0);
}


/**
 * Convert a normalized value to the range of a parameter. This is the opposite of NormalizeValue.
 *
 * @param track The track to which the device belongs
 * @param deviceIndex The index of the device to which the parameter belongs
 * @param paramIndex The index of the parameter
 * @param value The value in the range of [0..1]
 * @return The value in the range of the parameter
 */
double Parameter::DenormalizeValue(MediaTrack* track, int deviceIndex, int paramIndex, double value) noexcept
{
	double minimum{ 0 };
	double maximum{ 1 };
	double middle{ 0.5 };
	TrackFX_GetParamEx(track, deviceIndex, paramIndex, &minimum, &maximum, &middle);
	if (middle <= minimum || middle >= maximum)
		return minimum + value * (maximum - minimum);
	return value < 0.5 ? minimum + 2 * value * (middle - minimum) : middle + (2 * value - 1) * (maximum - middle);
}
