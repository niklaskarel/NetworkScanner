#pragma once
#include <QMainWindow>
#include <QThread>

class QLineEdit;

namespace NetworkScanner::Ui
{
	class DeviceTableModel;

	// Main window; starts and stops the network thread.
	class MainWindow : public QMainWindow
	{
		Q_OBJECT
	public:
		explicit MainWindow(QWidget* parent = nullptr);
		~MainWindow() override;

	signals:
		void startScanRequested(const QString& subnet);
		void autoRefreshRequested(bool on);

	protected:
		void keyPressEvent(QKeyEvent* event) override;    // Enter in the address field = Scan

	private:
		void createHelpMenu(const QString& logFile);
		void scan();

		QThread m_networkThread;
		QLineEdit* m_subnetEdit = nullptr;
		DeviceTableModel* m_model = nullptr;
		QString m_scannedSubnet;    // the last scanned network
	};
}
