// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include "FunctionExecutor.h"


/**
 * Add a function for execution.
 *
 * @param f The function too add for execution
 */
void FunctionExecutor::AddFunction(std::function<void(void)> f)
{
	const std::lock_guard<std::mutex> lock(this->execMutex);
	this->tasks.push_back(f);
}


/**
 * Execute all registered functions.
 */
void FunctionExecutor::ExecuteFunctions()
{
	// Do not hold the lock during execution since the tasks might add new functions (e.g. for logging)
	std::vector<std::function<void(void)>> currentTasks;
	{
		const std::lock_guard<std::mutex> lock(this->execMutex);
		currentTasks.swap(this->tasks);
	}
	for (auto &task : currentTasks)
		task();
}
