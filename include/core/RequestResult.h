#pragma once
#include <QString>
#include <QVariant>

#include <expected>

namespace NetworkScanner::Core
{
	// Result of a request: a value, or the reason why it failed.
	enum class RequestError
	{
		Timeout,         // no answer after all attempts
		NotSent,         // the system refused to send the request
		NoPermission,    // ping is not allowed for this user
		DeviceError,     // the device answered with an error
		InvalidSubnet
	};

	inline QString toString(RequestError error)
	{
		switch (error)
		{
		case RequestError::Timeout:
			return "TIMEOUT";
		case RequestError::NotSent:
			return "NOT SENT";
		case RequestError::NoPermission:
			return "NO PERMISSION";
		case RequestError::DeviceError:
			return "DEVICE ERROR";
		case RequestError::InvalidSubnet:
			return "INVALID SUBNET";
		}
		return "UNKNOWN ERROR";
	}

	// Either the value or the reason why there is none.
	using SendResult = std::expected<void, RequestError>;
	using RequestResult = std::expected<QVariant, RequestError>;
}
