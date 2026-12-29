#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtQuickTest/quicktest.h>

class GuiTestSetup : public QObject
{
	Q_OBJECT

public Q_SLOTS:
	void applicationAvailable()
	{
		QQuickStyle::setStyle(QStringLiteral("Default"));
		QQuickWindow::setSceneGraphBackend(QSGRendererInterface::Software);
	}

	void qmlEngineAvailable(QQmlEngine *engine)
	{
		engine->addImportPath(QStringLiteral(QUICK_TEST_SOURCE_DIR "/imports"));
	}
};

QUICK_TEST_MAIN_WITH_SETUP(trikGuiTests, GuiTestSetup)

#include "main.moc"
