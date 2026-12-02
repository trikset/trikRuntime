# Copyright 2015 CyberTech Labs Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#   http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

TEMPLATE = lib

include(../global.pri)
# QOverload/QConstOverload (needed for overloaded error signal) affected by deprecation define
DEFINES -= QT_DISABLE_DEPRECATED_BEFORE=0x050F00

PUBLIC_HEADERS += \
	$$PWD/include/trikNetwork/connection.h \
	$$PWD/include/trikNetwork/trikNetworkDeclSpec.h \
	$$PWD/include/trikNetwork/mailboxFactory.h \
	$$PWD/include/trikNetwork/mailboxInterface.h \
	$$PWD/include/trikNetwork/trikServer.h \

HEADERS += \
	$$PWD/src/mailbox.h \
	$$PWD/src/mailboxConnection.h \
	$$PWD/src/mailboxServer.h \

SOURCES += \
	$$PWD/src/connection.cpp \
	$$PWD/src/mailbox.cpp \
	$$PWD/src/mailboxConnection.cpp \
	$$PWD/src/mailboxFactory.cpp \
	$$PWD/src/mailboxServer.cpp \
	$$PWD/src/trikServer.cpp \

INCLUDEPATH += $$PWD/include \
	$$PWD/../trikKernel/include \

QT += network

DEFINES += TRIKNETWORK_LIBRARY

links(trikRuntimeQsLog trikKernel)

installs()
