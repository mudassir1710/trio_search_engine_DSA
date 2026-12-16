#pragma once

#include <cstdlib>
#include <string>

#include "third_party/httplib.h"
#include "third_party/json.hpp"


// ======================================================
// ADMIN AUTHORIZATION
// ======================================================

class AdminAuth
{
private:

    std::string password;

    // Compare the complete strings without stopping
    // at the first mismatching character.

    static bool matches(
        const std::string& expected,
        const std::string& provided
    )
    {
        if (expected.size() != provided.size())
        {
            return false;
        }

        unsigned int difference = 0;

        for (size_t i = 0; i < expected.size(); ++i)
        {
            difference |=
                static_cast<unsigned char>(expected[i]) ^
                static_cast<unsigned char>(provided[i]);
        }

        return difference == 0;
    }


public:

    AdminAuth()
    {
        // Read the password from the server environment.

        const char* value =
            std::getenv("FOLIO_ADMIN_PASSWORD");

        if (value != nullptr)
        {
            password = value;
        }
    }


    bool enabled() const
    {
        return password.size() >= 12;
    }


    bool authorized(
        const httplib::Request& request
    ) const
    {
        if (!enabled())
        {
            return false;
        }

        const std::string suppliedPassword =
            request.get_header_value(
                "X-Admin-Password"
            );

        return matches(
            password,
            suppliedPassword
        );
    }


    bool requireAuthorization(
        const httplib::Request& request,
        httplib::Response& response
    ) const
    {
        using Json = nlohmann::json;

        response.set_header(
            "Cache-Control",
            "no-store"
        );

        if (!enabled())
        {
            response.status = 503;

            Json result = {
                {"ok", false},
                {"error",
                 "Document insertion is currently disabled."}
            };

            response.set_content(
                result.dump(),
                "application/json; charset=utf-8"
            );

            return false;
        }

        if (!authorized(request))
        {
            response.status = 403;

            Json result = {
                {"ok", false},
                {"error", "Incorrect admin password."}
            };

            response.set_content(
                result.dump(),
                "application/json; charset=utf-8"
            );

            return false;
        }

        return true;
    }
};