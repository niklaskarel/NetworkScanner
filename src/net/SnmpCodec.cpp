#include "SnmpCodec.h"

#include <QByteArrayView>

namespace NetworkScanner::Net
{
	// Message: SEQUENCE { version = 1 (v2c), community, PDU }
	// PDU:     { request-id, error-status, error-index,
	//            SEQUENCE OF SEQUENCE { OID, value } }
	// GetBulk uses the two error fields for non-repeaters and max-repetitions.
	// Every element is encoded as tag, length, content.

	// Helpers, visible only in this file
	namespace
	{

		// Types of a value, the first byte of each TLV
		enum Tag : quint8
		{
			Integer = 0x02,
			OctetString = 0x04,
			Null = 0x05,
			ObjectId = 0x06,
			Sequence = 0x30,
			Counter32 = 0x41,
			Gauge32 = 0x42,
			TimeTicks = 0x43,
			Counter64 = 0x46,
			GetRequest = 0xA0,
			Response = 0xA2,
			GetBulkRequest = 0xA5
		};

		constexpr qint32 Version2c = 1;

		// ---- Encoding ----

		// Packs content as type, length, value (TLV).
		// "public" becomes 04 06 70 75 62 6C 69 63
		QByteArray tlv(quint8 tag, const QByteArray& content)
		{
			QByteArray out(1, static_cast<char>(tag));
			const auto size = content.size();
			if (size < 128)
			{
				out.append(static_cast<char>(size));
			}
			else
			{
				out.append(static_cast<char>(0x82));    // the next 2 bytes are the length
				out.append(static_cast<char>(size >> 8));
				out.append(static_cast<char>(size & 0xFF));
			}
			return out + content;
		}

		QByteArray encodeInteger(qint32 value)
		{
			QByteArray content;
			bool more = true;
			while (more)
			{
				const qint8 byte = static_cast<qint8>(value & 0xFF);
				content.prepend(byte);
				value >>= 8;
				// Finished when the rest only repeats the sign of this byte
				more = value != (byte < 0 ? -1 : 0);
			}
			return tlv(Integer, content);
		}

		void appendOidPart(QByteArray& out, quint32 part)
		{
			// 7 bits per byte; the high bit means "more bytes follow".
			for (int shift = 28; shift > 0; shift -= 7)
			{
				if (part >> shift)
					out.append(static_cast<char>(((part >> shift) & 0x7F) | 0x80));
			}
			out.append(static_cast<char>(part & 0x7F));
		}

		// 1.3.6.1 becomes 06 03 2B 06 01
		QByteArray encodeOid(const Oid& oid)
		{
			Q_ASSERT_X(oid.size() >= 2, "encodeOid", "an OID needs at least two numbers");
			QByteArray content;
			appendOidPart(content, oid[0] * 40 + oid[1]);    // the first two share a byte
			for (qsizetype i = 2; i < oid.size(); i++)
				appendOidPart(content, oid[i]);
			return tlv(ObjectId, content);
		}

		// Builds a whole message: TLVs inside TLVs, from the inside out
		QByteArray encodeRequest(quint8 pduTag,
								 const QByteArray& community,
								 qint32 requestId,
								 qint32 second,
								 qint32 third,
								 const QVector<Oid>& oids)
		{
			QByteArray varBinds;
			for (const Oid& oid : oids)
				varBinds += tlv(Sequence, encodeOid(oid) + tlv(Null, {}));

			const QByteArray pdu =
				encodeInteger(requestId) + encodeInteger(second) + encodeInteger(third) + tlv(Sequence, varBinds);
			return tlv(Sequence, encodeInteger(Version2c) + tlv(OctetString, community) + tlv(pduTag, pdu));
		}

		// ---- Decoding ----

		// The value, or a message that says what is wrong with the bytes
		template <typename T> using Decoded = std::expected<T, QString>;

		std::unexpected<QString> invalid(const QString& message)
		{
			return std::unexpected(message);
		}

		// The bytes hold the number with the highest byte first
		Decoded<qint32> toInteger(QByteArrayView content)
		{
			if (content.isEmpty() || content.size() > 4)
				return invalid(QString("a number has %1 bytes, allowed are 1 to 4").arg(content.size()));
			qint32 value = static_cast<qint8>(content[0]);    // keeps the sign
			for (qsizetype i = 1; i < content.size(); i++)
				value = (value << 8) | static_cast<quint8>(content[i]);
			return value;
		}

		Decoded<quint64> toUnsigned(QByteArrayView content, qsizetype maxBytes)
		{
			if (content.size() > 1 && content[0] == 0)    // zero byte keeps it positive
				content = content.sliced(1);
			if (content.isEmpty() || content.size() > maxBytes)
				return invalid(QString("a counter has %1 bytes, allowed are 1 to %2").arg(content.size()).arg(maxBytes));
			quint64 value = 0;
			for (char byte : content)
				value = (value << 8) | static_cast<quint8>(byte);
			return value;
		}

		// Reverse of encodeOid
		Decoded<Oid> toOid(QByteArrayView content)
		{
			Oid oid;
			quint64 part = 0;
			bool complete = false;
			for (char c : content)
			{
				const quint8 byte = static_cast<quint8>(c);
				part = (part << 7) | (byte & 0x7F);
				if (part > 0xFFFFFFFFu)
					return invalid("a part of an OID is larger than 32 bits");
				complete = !(byte & 0x80);
				if (!complete)
					continue;
				if (oid.isEmpty())
				{
					const quint32 first = qMin(static_cast<quint32>(part) / 40, 2u);
					oid << first << static_cast<quint32>(part) - first * 40;
				}
				else
				{
					oid << static_cast<quint32>(part);
				}
				part = 0;
			}
			if (!complete)
				return invalid(content.isEmpty() ? "an OID is empty" : "an OID ends in the middle of a number");
			return oid;
		}

		// Turns the content into the C++ type that fits its tag
		Decoded<QVariant> toValue(quint8 tag, QByteArrayView content)
		{
			const auto toVariant = [](const auto& value) { return QVariant::fromValue(value); };
			switch (tag)
			{
			case Integer:
				return toInteger(content).transform(toVariant);
			case OctetString:
				return content.toByteArray();
			case ObjectId:
				return toOid(content).transform(toVariant);
			case Counter32:
			case Gauge32:
			case TimeTicks:
				return toUnsigned(content, 4).transform([](quint64 value) { return QVariant(static_cast<quint32>(value)); });
			case Counter64:
				return toUnsigned(content, 8).transform(toVariant);
			}
			return QVariant();    // no value: NULL, "no such object", "end of MIB" or unknown type
		}

		// Reads element after element and never past the end of the data.
		class Reader
		{
		public:
			struct Element
			{
				quint8 tag = 0;
				QByteArrayView content;
			};

			explicit Reader(QByteArrayView data)
				: m_data(data)
			{
			}

			bool atEnd() const
			{
				return m_data.isEmpty();
			}

			// name is used in the message only
			Decoded<Element> read(const QString& name)
			{
				if (m_data.size() < 2)
					return invalid(QString("the data ends before the %1").arg(name));
				const quint8 tag = static_cast<quint8>(m_data[0]);
				quint64 length = static_cast<quint8>(m_data[1]);
				qsizetype header = 2;
				if (length & 0x80)
				{    // long form
					const qsizetype lengthBytes = static_cast<qsizetype>(length & 0x7F);
					header += lengthBytes;
					if (lengthBytes < 1 || lengthBytes > 4 || m_data.size() < header)
						return invalid(QString("the length of the %1 is not valid").arg(name));
					length = 0;
					for (qsizetype i = 2; i < header; i++)
						length = (length << 8) | static_cast<quint8>(m_data[i]);
				}
				const qsizetype available = m_data.size() - header;
				if (length > static_cast<quint64>(available))
					return invalid(QString("the %1 needs %2 bytes, only %3 are left").arg(name).arg(length).arg(available));
				const Element element{tag, m_data.sliced(header, static_cast<qsizetype>(length))};
				m_data = m_data.sliced(header + static_cast<qsizetype>(length));
				return element;
			}

			Decoded<QByteArrayView> read(Tag expected, const QString& name)
			{
				const auto element = read(name);
				if (!element)
					return invalid(element.error());
				if (element->tag != expected)
					return invalid(QString("the %1 has type 0x%2 instead of 0x%3")
									   .arg(name)
									   .arg(element->tag, 2, 16, QChar('0'))
									   .arg(static_cast<int>(expected), 2, 16, QChar('0')));
				return element->content;
			}

			Decoded<qint32> readInteger(const QString& name)
			{
				return read(Integer, name).and_then(toInteger);
			}

		private:
			QByteArrayView m_data;
		};

		// One pair of OID and value
		Decoded<VarBind> readVarBind(Reader& list)
		{
			const auto content = list.read(Sequence, "OID/value pair");
			if (!content)
				return invalid(content.error());
			Reader pair(*content);
			const auto oid = pair.read(ObjectId, "OID").and_then(toOid);
			if (!oid)
				return invalid(oid.error());
			const auto value = pair.read("value").and_then([](const Reader::Element& e) { return toValue(e.tag, e.content); });
			if (!value)
				return invalid(value.error());
			return VarBind{*oid, *value};
		}
	}

	QByteArray SnmpCodec::encodeGet(const QByteArray& community, qint32 requestId, const QVector<Oid>& oids)
	{
		return encodeRequest(GetRequest, community, requestId, 0, 0, oids);
	}

	QByteArray
		SnmpCodec::encodeGetBulk(const QByteArray& community, qint32 requestId, const QVector<Oid>& oids, int maxRepetitions)
	{
		return encodeRequest(GetBulkRequest, community, requestId, 0, maxRepetitions, oids);
	}

	std::expected<SnmpResponse, QString> SnmpCodec::decode(const QByteArray& datagram)
	{
		const auto message = Reader(datagram).read(Sequence, "message");
		if (!message)
			return invalid(message.error());

		Reader body(*message);
		const auto version = body.readInteger("version");
		if (!version)
			return invalid(version.error());
		if (*version != Version2c)
			return invalid(QString("the SNMP version is %1 instead of %2 (v2c)").arg(*version).arg(Version2c));
		if (const auto community = body.read(OctetString, "community"); !community)
			return invalid(community.error());
		const auto pdu = body.read(Response, "response");
		if (!pdu)
			return invalid(pdu.error());

		Reader fields(*pdu);
		const auto requestId = fields.readInteger("request id");
		if (!requestId)
			return invalid(requestId.error());
		const auto errorStatus = fields.readInteger("error status");
		if (!errorStatus)
			return invalid(errorStatus.error());
		if (const auto errorIndex = fields.readInteger("error index"); !errorIndex)
			return invalid(errorIndex.error());
		const auto list = fields.read(Sequence, "list of values");
		if (!list)
			return invalid(list.error());

		SnmpResponse response{*requestId, *errorStatus, {}};
		Reader varBinds(*list);
		while (!varBinds.atEnd())
		{
			const auto varBind = readVarBind(varBinds);
			if (!varBind)
				return invalid(varBind.error());
			response.values.append(*varBind);
		}
		return response;
	}
}
