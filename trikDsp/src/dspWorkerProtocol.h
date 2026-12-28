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

#pragma once

#include "dspConverters.h"
#include "dspSource.h"
#include <trik/buffer.h>

#include <cerrno>
#include <sys/socket.h>
#include <type_traits>

namespace trikDsp::worker {

static_assert(trikKernel::dspInputWidth == IMG_WIDTH && trikKernel::dspInputHeight == IMG_HEIGHT);
static_assert(trikKernel::dspInputFrameSize == BUFFER_SIZE && trikKernel::dspInputRegions == TRIK_INPUT_REGIONS);
static_assert(trikKernel::dspInputBuffersPerRegion == TRIK_INPUT_BUFFERS);
static_assert(trikKernel::dspInputBufferTotal == TRIK_INPUT_TOTAL);

// Private, native ABI: both endpoints are built and installed together.
// One packet per request/reply, with at most one outstanding request.
enum class Command : uint32_t { Init, Step };
enum class Status : uint32_t { Ok, Rejected, Unconfirmed, IpcStartFailed, InitFailed };

struct Request {
	Command command = Command::Init;
	Algorithm algorithm {};
	AlgoDescriptor descriptor {};
	uint32_t bufferIdx = 0;
	trik_cv_algorithm_in_args in {};
};

struct Reply {
	Status status = Status::Unconfirmed;
	uint32_t outputPhys = 0;
	uint32_t outputSize = 0;
	trik_cv_algorithm_out_args out {};
};

static_assert(std::is_trivially_copyable_v<Request> && std::is_trivially_copyable_v<Reply>);

template<typename Packet>
bool sendPacket(int fd, const Packet &packet, int flags = 0)
{
	ssize_t count;
	do {
		count = ::send(fd, &packet, sizeof(packet), flags | MSG_NOSIGNAL);
	} while (count < 0 && errno == EINTR);
	return count == static_cast<ssize_t>(sizeof(packet));
}

template<typename Packet>
bool receivePacket(int fd, Packet &packet, int flags = 0)
{
	ssize_t count;
	do {
		count = ::recv(fd, &packet, sizeof(packet), MSG_TRUNC | flags);
	} while (count < 0 && errno == EINTR);
	return count == static_cast<ssize_t>(sizeof(packet));
}

} // namespace trikDsp::worker
