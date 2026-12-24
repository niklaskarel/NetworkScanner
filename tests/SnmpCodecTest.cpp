#include "SnmpCodec.h"

#include "QtPrinters.h"

#include <gtest/gtest.h>

#include <limits>

namespace NetworkScanner::Net
{
	// The byte sequences were recorded from Net-SNMP 5.9 (snmpget, snmpbulkget, snmpd).
	namespace
	{
		const Oid SysName{1, 3, 6, 1, 2, 1, 1, 5, 0};
		const Oid SysUpTime{1, 3, 6, 1, 2, 1, 1, 3, 0};

		QByteArray sysNameResponse()
		{
			return QByteArray::fromHex("3044020101"
									   "04067075626c6963"
									   "a237"
									   "020407d59e33"
									   "020100"
									   "020100"
									   "3029"
									   "3017"
									   "06082b06010201010500"
									   "040b746573742d726f75746572"
									   "300e"
									   "06082b06010201010300"
									   "430200c8");
		}

		// Response with one value: OID 1.3.6.1.2.1.1.5.0 and the given content
		QByteArray responseWithValue(const QByteArray& valueHex)
		{
			const QByteArray value = QByteArray::fromHex(valueHex);
			const auto wrap = [](char tag, const QByteArray& content) {
				return QByteArray(1, tag) + static_cast<char>(content.size()) + content;
			};
			const QByteArray varBind = wrap(0x30, QByteArray::fromHex("06082b06010201010500") + value);
			const QByteArray pdu = QByteArray::fromHex("020101"
													   "020100"
													   "020100") +
								   wrap(0x30, varBind);
			return wrap(0x30,
						QByteArray::fromHex("020101"
											"04067075626c6963") +
							wrap(static_cast<char>(0xA2), pdu));
		}
	}

	TEST(SnmpCodec, EncodesGet)
	{
		const QByteArray expected = QByteArray::fromHex("3037020101"
														"04067075626c6963"
														"a02a"
														"020407d59e33"
														"020100"
														"020100"
														"301c"
														"300c"
														"06082b06010201010500"
														"0500"
														"300c"
														"06082b06010201010300"
														"0500");
		EXPECT_EQ(SnmpCodec::encodeGet("public", 0x07D59E33, {SysName, SysUpTime}), expected);
	}

	TEST(SnmpCodec, EncodesGetBulk)
	{
		const Oid ifEntry{1, 3, 6, 1, 2, 1, 2, 2, 1};
		const QByteArray expected = QByteArray::fromHex("3057020101"
														"04067075626c6963"
														"a54a"
														"0204467f0e3e"
														"020100"
														"020103"
														"303c"
														"300d"
														"06092b060102010202010"
														"2"
														"0500"
														"300d"
														"06092b0601020102020108"
														"0500"
														"300d"
														"06092b060102010202010a"
														"0500"
														"300d"
														"06092b0601020102020110"
														"0500");
		EXPECT_EQ(SnmpCodec::encodeGetBulk(
					  "public", 0x467F0E3E, {ifEntry + Oid{2}, ifEntry + Oid{8}, ifEntry + Oid{10}, ifEntry + Oid{16}}, 3),
				  expected);
	}

	TEST(SnmpCodec, DecodesSysName)
	{
		const auto response = SnmpCodec::decode(sysNameResponse());
		ASSERT_TRUE(response.has_value());
		EXPECT_EQ(response->requestId, 0x07D59E33);
		EXPECT_EQ(response->errorStatus, 0);
		ASSERT_EQ(response->values.size(), 2);
		EXPECT_EQ(response->values[0].oid, SysName);
		EXPECT_EQ(response->values[0].value.toString(), QString("test-router"));
		EXPECT_EQ(response->values[1].oid, SysUpTime);
		EXPECT_EQ(response->values[1].value.toUInt(), 200u);
	}

	TEST(SnmpCodec, DecodesValueTypes)
	{
		const auto value = [](const QByteArray& hex) {
			const auto response = SnmpCodec::decode(responseWithValue(hex));
			return response && response->values.size() == 1 ? response->values[0].value : QVariant("decode failed");
		};
		EXPECT_EQ(value("0201ff"), QVariant(-1));                        // INTEGER
		EXPECT_EQ(value("410500fffffed8"), QVariant(4'294'967'000u));    // Counter32
		EXPECT_EQ(value("460900ffffffffffffffff"),                       // Counter64
				  QVariant(std::numeric_limits<quint64>::max()));
		EXPECT_FALSE(value("8200").isValid());    // end of MIB
		EXPECT_FALSE(value("0500").isValid());    // NULL
	}

	TEST(SnmpCodec, RoundTripsIntegersAndOids)
	{
		const Oid oid{1, 3, 6, 1, 127, 128, 16'384, 4'294'967'295u};
		for (qint32 id : {0,
						  1,
						  127,
						  128,
						  255,
						  256,
						  32'767,
						  32'768,
						  65'535,
						  -1,
						  -128,
						  -129,
						  std::numeric_limits<qint32>::max(),
						  std::numeric_limits<qint32>::min()})
		{
			// A request has the layout of a response, only the PDU tag differs.
			QByteArray message = SnmpCodec::encodeGet("public", id, {oid});
			message[message.indexOf("public") + 6] = static_cast<char>(0xA2);
			const auto response = SnmpCodec::decode(message);
			ASSERT_TRUE(response.has_value());
			EXPECT_EQ(response->requestId, id);
			ASSERT_EQ(response->values.size(), 1);
			EXPECT_EQ(response->values[0].oid, oid);
		}
	}

	TEST(SnmpCodec, RejectsDamagedDatagrams)
	{
		EXPECT_FALSE(SnmpCodec::decode({}).has_value());
		const QByteArray good = sysNameResponse();
		for (qsizetype size = 0; size < good.size(); size++)
			EXPECT_FALSE(SnmpCodec::decode(good.first(size)).has_value());
		// A request is not a response.
		EXPECT_FALSE(SnmpCodec::decode(SnmpCodec::encodeGet("public", 1, {SysName})));
	}

	TEST(SnmpCodec, SaysWhatIsWrong)
	{
		const auto reason = [](const QByteArray& datagram) {
			const auto response = SnmpCodec::decode(datagram);
			return response ? QString("no error") : response.error();
		};
		EXPECT_EQ(reason({}), QString("the data ends before the message"));
		EXPECT_EQ(reason(sysNameResponse().first(20)), QString("the message needs 68 bytes, only 18 are left"));
		EXPECT_EQ(reason(responseWithValue("02050102030405")), QString("a number has 5 bytes, allowed are 1 to 4"));
		EXPECT_EQ(reason(responseWithValue("41050102030405")), QString("a counter has 5 bytes, allowed are 1 to 4"));
		EXPECT_EQ(reason(responseWithValue("06022b86")), QString("an OID ends in the middle of a number"));
		EXPECT_EQ(reason(SnmpCodec::encodeGet("public", 1, {SysName})), QString("the response has type 0xa0 instead of 0xa2"));
	}
}
