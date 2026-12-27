/* Copyright 2026 CyberTech Labs Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License. */

#include "physicalMemoryMapper.h"

#ifdef Q_OS_LINUX
#	include <sys/mman.h>
#endif

namespace trikHal {

MappedMemory::~MappedMemory()
{
	reset();
}

void MappedMemory::reset()
{
#ifdef Q_OS_LINUX
	if (mBase) {
		::munmap(mBase, mLength);
	}
#endif
	mBase = nullptr;
	mLength = 0;
	mData = nullptr;
}

MappedMemory::MappedMemory(MappedMemory &&other) noexcept
	: mBase(other.mBase)
	, mLength(other.mLength)
	, mData(other.mData)
{
	other.mBase = nullptr;
	other.mLength = 0;
	other.mData = nullptr;
}

MappedMemory &MappedMemory::operator=(MappedMemory &&other) noexcept
{
	if (this != &other) {
		reset();
		mBase = other.mBase;
		mLength = other.mLength;
		mData = other.mData;
		other.mBase = nullptr;
		other.mLength = 0;
		other.mData = nullptr;
	}
	return *this;
}

}
