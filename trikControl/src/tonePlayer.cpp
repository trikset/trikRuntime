/* Copyright 2016 Artem Sharganov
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

#include "tonePlayer.h"

#include <QsLog.h>

using namespace trikControl;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)

TonePlayer::TonePlayer()
{
	mTimer.setSingleShot(true);
	initializeAudio();
	mDevice = new AudioSynthDevice(mFormat.sampleRate(), mFormat.sampleSize(), this);
	mOutput = new QAudioOutput(mFormat, this);
}

void TonePlayer::initializeAudio()
{
	mFormat.setChannelCount(CHANNEL_COUNT);
	mFormat.setSampleRate(SAMPLE_RATE);
	mFormat.setSampleSize(SAMPLE_SIZE);
	mFormat.setSampleType(QAudioFormat::SampleType::SignedInt);
	mFormat.setCodec("audio/pcm");

	connect(&mTimer, &QTimer::timeout, this, &TonePlayer::stop);

	QAudioDeviceInfo info(QAudioDeviceInfo::defaultOutputDevice());
	if (!info.isFormatSupported(mFormat)) {
		mFormat = info.nearestFormat(mFormat);
		QLOG_INFO() << "Specified format is not supported. The nearest one is:"
					<< "channel count: " << mFormat.channelCount() << ";"
					<< "sample rate: " << mFormat.sampleRate() << ";"
					<< "sample size: " << mFormat.sampleSize() << ";"
					<< "sample type: " << mFormat.sampleType() << ";"
					<< "codec: " << mFormat.codec();
	}
}

void TonePlayer::play(int freqHz, int durationMs)
{
	mDevice->start(freqHz);
	const auto state = mOutput->state();
	QLOG_INFO() << "Device started. Output state is" << state;
	switch (state) {
		case QAudio::ActiveState:
			mOutput->suspend();
			mDevice->reset();
			mOutput->resume();
			break;
		case QAudio::SuspendedState:
			mOutput->resume();
			break;
		case QAudio::StoppedState:
			mOutput->start(mDevice);
			break;
		case QAudio::IdleState:
			mOutput->start(mDevice);
			break;
		case QAudio::InterruptedState:
				QLOG_ERROR() << "Audio device was interrupted previously";
				mOutput->start(mDevice);
			break;
	}

	mTimer.setInterval(durationMs);
	mTimer.start();
}

void TonePlayer::stop()
{
	mTimer.stop();
	mOutput->suspend();
	mOutput->reset();
}

#else // Qt6 multimedia API
// Uses QMediaPlayer with a temporary WAV file for tone playback.
// Qt6's QAudioOutput no longer has start/suspend/resume; audio is
// played through QMediaPlayer from a file or stream.

#include <QtCore/QDir>
#include <QtCore/QTemporaryDir>
#include <QtMultimedia/QMediaPlayer>
#include <QtMultimedia/QAudioOutput>
#include <QtMultimedia/QAudioDevice>
#include <QtMultimedia/QMediaDevices>

static QString generateToneWav(int freqHz, int durationMs)
{
	auto tmpDir = QTemporaryDir();
	auto path = tmpDir.path() + "/tone.wav";
	// Generate a 16-bit PCM sine wave and write it as a minimal WAV.
	int sampleRate = 22050;
	int totalSamples = sampleRate * durationMs / 1000;
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly)) {
		QLOG_ERROR() << "Can't open temp tone file:" << path;
		return {};
	}
	auto write16 = [&f](qint16 v) { f.write(reinterpret_cast<char*>(&v), 2); };
	auto write32 = [&f](qint32 v) { f.write(reinterpret_cast<char*>(&v), 4); };
	auto write = [&f](const char *s) { f.write(s, strlen(s)); };
	// WAV header
	write("RIFF"); write32(36 + totalSamples * 2);
	write("WAVEfmt "); write32(16);   // chunk size
	write16(1);                        // PCM
	write16(1);                        // mono
	write32(sampleRate);               // sample rate
	write32(sampleRate * 2);           // byte rate
	write16(2);                        // block align
	write16(16);                       // bits per sample
	write("data"); write32(totalSamples * 2);
	for (int i = 0; i < totalSamples; ++i) {
		qint16 sample = static_cast<qint16>(qSin(2 * M_PI * freqHz * i / sampleRate) * 16000);
		write16(sample);
	}
	f.close();
	return path;
}

TonePlayer::TonePlayer()
{
	mTimer.setSingleShot(true);
	connect(&mTimer, &QTimer::timeout, this, &TonePlayer::stop);
}

void TonePlayer::play(int freqHz, int durationMs)
{
	auto path = generateToneWav(freqHz, durationMs);
	mPlayer.reset(new QMediaPlayer());
	auto audioOut = new QAudioOutput(QMediaDevices::defaultAudioOutput());
	mPlayer->setAudioOutput(audioOut);
	mPlayer->setSource(QUrl::fromLocalFile(path));
	mPlayer->play();
	mTimer.setInterval(durationMs);
	mTimer.start();
}

void TonePlayer::stop()
{
	mTimer.stop();
	if (mPlayer) {
		mPlayer->stop();
		mPlayer.reset();
	}
}
#endif