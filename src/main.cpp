#include "MainWindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char* argv[])
{
	QApplication app(argc, argv);
	QCoreApplication::setOrganizationName("NetworkScanner");
	QCoreApplication::setApplicationName("NetworkScanner");
	QApplication::setWindowIcon(QIcon(":/scanner.png"));

	NetworkScanner::Ui::MainWindow window;
	window.resize(900, 500);
	window.show();
	return app.exec();
}
