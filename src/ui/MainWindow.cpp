#include "MainWindow.h"

#include "DeviceTableModel.h"
#include "ScanController.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTableView>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace NetworkScanner::Ui
{
	MainWindow::MainWindow(QWidget* parent)
		: QMainWindow(parent)
	{
		const QString lastSubnet = QSettings().value("scan/subnet", "192.168.1.0/24").toString();
		m_subnetEdit = new QLineEdit(lastSubnet, this);
		auto* scanButton = new QPushButton(tr("Scan"), this);
		auto* refreshButton = new QPushButton(tr("Auto refresh"), this);
		refreshButton->setCheckable(true);
		refreshButton->setToolTip(tr("Checks the network again every 10 seconds"));
		m_model = new DeviceTableModel(this);
		auto* table = new QTableView(this);
		auto* sortedModel = new QSortFilterProxyModel(this);
		sortedModel->setSourceModel(m_model);
		sortedModel->setSortRole(DeviceTableModel::SortRole);
		sortedModel->setSortCaseSensitivity(Qt::CaseInsensitive);
		table->setModel(sortedModel);
		table->setSortingEnabled(true);    // click a header to sort by it
		table->sortByColumn(DeviceTableModel::Address, Qt::AscendingOrder);
		table->horizontalHeader()->setStretchLastSection(true);

		auto* top = new QHBoxLayout;
		top->addWidget(m_subnetEdit);
		top->addWidget(scanButton);
		top->addWidget(refreshButton);
		auto* central = new QWidget(this);
		auto* layout = new QVBoxLayout(central);
		layout->addLayout(top);
		layout->addWidget(table);
		setCentralWidget(central);

		const QString logFile = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/scanner.log";
		createHelpMenu(logFile);

		auto* controller = new Core::ScanController(logFile);    // no parent: it changes thread
		controller->moveToThread(&m_networkThread);
		connect(&m_networkThread, &QThread::started, controller, &Core::ScanController::init);
		connect(&m_networkThread, &QThread::finished, controller, &QObject::deleteLater);
		connect(this, &MainWindow::startScanRequested, controller, &Core::ScanController::startScan);
		connect(this, &MainWindow::autoRefreshRequested, controller, &Core::ScanController::setAutoRefresh);
		connect(controller, &Core::ScanController::deviceUpdated, this, [this](const Core::DeviceInfo& device) {
			// A late answer from the previous network does not belong in the table
			if (device.address.isInSubnet(QHostAddress::parseSubnet(m_scannedSubnet)))
				m_model->updateDevice(device);
		});
		connect(controller, &Core::ScanController::errorOccurred, this, [this](const QString& text) {
			statusBar()->showMessage(text);
		});
		connect(scanButton, &QPushButton::clicked, this, &MainWindow::scan);
		connect(refreshButton, &QPushButton::toggled, this, [this, scanButton](bool on) {
			m_subnetEdit->setEnabled(!on);
			scanButton->setEnabled(!on);
			if (on && m_subnetEdit->text().trimmed() != m_scannedSubnet)
				scan();
			emit autoRefreshRequested(on);
			statusBar()->showMessage(on ? tr("Auto refresh is on: every 10 seconds") : tr("Auto refresh is off"));
		});

		m_networkThread.start();
	}

	MainWindow::~MainWindow()
	{
		m_networkThread.quit();
		m_networkThread.wait();
	}

	void MainWindow::keyPressEvent(QKeyEvent* event)
	{
		// Return is the main key, Enter the one on the number pad
		const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
		if (enter && m_subnetEdit->hasFocus())
		{
			if (!event->isAutoRepeat())    // ignore a key that is held down
				scan();
			return;
		}
		QMainWindow::keyPressEvent(event);
	}

	void MainWindow::scan()
	{
		const QString subnet = m_subnetEdit->text().trimmed();
		QSettings().setValue("scan/subnet", subnet);
		m_model->clear();
		m_scannedSubnet = subnet;
		emit startScanRequested(subnet);
	}

	void MainWindow::createHelpMenu(const QString& logFile)
	{
		const QString text = tr(R"(
<h3>Scan</h3>
<p>Enter a network, for example <b>192.168.1.0/24</b> for all addresses from 192.168.1.1 to 192.168.1.254,
and click <b>Scan</b>. Every address is asked once. The devices that answer appear in the table.</p>

<h3>Auto refresh</h3>
<p>Checks the last scanned network again every 10 seconds. New devices appear, the latency is updated,
and devices that stop answering turn red. In large networks a round can take longer than 10 seconds.</p>

<h3>Columns</h3>
<table cellpadding="4">
<tr><td><b>Address</b></td><td>Green: the device answers. Red: it stopped answering.</td></tr>
<tr><td><b>Latency</b></td><td>Time until the device answered.</td></tr>
<tr><td><b>Name</b></td><td>Reported by the device or by the network's name server.</td></tr>
<tr><td><b>Uptime</b></td><td>Time since the device's SNMP service started, usually since it was switched on.</td></tr>
<tr><td><b>Traffic in / out</b></td><td>Data received and sent, summed over all network ports of the device.</td></tr>
</table>

<h3>Uptime and traffic</h3>
<p>Both are read with SNMP every 10 seconds from devices that have SNMP version 2c switched on with the community
(password) <b>public</b>. Traffic is calculated from two readings and appears after about 10 seconds.
A dash (-) marks a value that the device does not provide.</p>

<h3>Log file</h3>
<p>%1</p>
)")
								 .arg(QDir::toNativeSeparators(logFile).toHtmlEscaped());

		auto* action = menuBar()->addMenu(tr("&Help"))->addAction(tr("How it works"));
		action->setShortcut(QKeySequence::HelpContents);
		connect(action, &QAction::triggered, this, [this, text] {
			QDialog dialog(this);
			dialog.setWindowTitle(tr("How it works"));
			dialog.resize(620, 560);
			auto* browser = new QTextBrowser(&dialog);
			browser->setHtml(text);
			auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
			connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
			auto* layout = new QVBoxLayout(&dialog);
			layout->addWidget(browser);
			layout->addWidget(buttons);
			dialog.exec();
		});
	}
}
