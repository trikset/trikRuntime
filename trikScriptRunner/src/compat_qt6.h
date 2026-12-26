#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
// trUtf8 was removed from QObject in Qt6. PythonQt generated wrappers
// call it as InterfaceClass::trUtf8(s) inherited from QObject in Qt5.
#	if !defined(QT_TR_UTF8_COMPAT)
#		define QT_TR_UTF8_COMPAT
#		include <QtCore/QByteArray>
static inline QByteArray trUtf8(const char *s)
{
	return QByteArray(s);
}
#	endif
#endif
