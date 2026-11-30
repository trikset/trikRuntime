# Copyright 2014 - 2016 CyberTech Co. Ltd., Yurii Litvinov, Iakov Kirilenko
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#	  http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

include(../global.pri)
# PythonQt submodule uses deprecated Qt APIs like QDateTime::toTime_t
DEFINES -= QT_DISABLE_DEPRECATED_BEFORE=0x050F00

QMAKE_CXXFLAGS -= -Werror=pedantic -pedantic-errors -Werror=cast-qual
PYTHONQTALL_CONFIG *= PythonQtCore PythonQtGui
include(PythonQt/extensions/PythonQt_QtAll/PythonQt_QtAll.pro)
