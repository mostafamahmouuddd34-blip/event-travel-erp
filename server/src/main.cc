// erp-server: the B2B event travel ERP backend.
//
//   erp-server                      run the HTTP API (default)
//   erp-server create-admin EMAIL "FULL NAME"
//                                   create the first owner account; password from
//                                   the ERP_ADMIN_PASSWORD environment variable

#include "core/config.h"
#include "core/password.h"
#include "core/validation.h"
#include "http/api.h"
#include "http/settings.h"

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>

#include <libpq-fe.h>

#include <cstdlib>
#include <iostream>
#include <thread>

namespace {

void installErrorHandling() {
    drogon::app().setExceptionHandler(
        [](const std::exception &ex, const drogon::HttpRequestPtr &req,
           std::function<void(const drogon::HttpResponsePtr &)> &&callback) {
            using erp::http::errorResponse;
            if (const auto *api = dynamic_cast<const erp::http::ApiError *>(&ex)) {
                callback(errorResponse(api->status(), api->code(), api->what()));
                return;
            }
            // Constraint errors: match the SQLSTATE when the driver supplies it, else the
            // server's message (Drogon's pipelined PostgreSQL connection leaves SQLSTATE empty).
            if (dynamic_cast<const drogon::orm::DrogonDbException *>(&ex)) {
                const auto *sql = dynamic_cast<const drogon::orm::SqlError *>(&ex);
                const std::string state = sql ? sql->sqlState() : std::string();
                const std::string message = ex.what();
                if (state == "23505" ||
                    message.find("violates unique constraint") != std::string::npos) {
                    callback(errorResponse(drogon::k409Conflict, "already_exists",
                                           "A record with these details already exists"));
                    return;
                }
                if (state == "23503" ||
                    message.find("violates foreign key constraint") != std::string::npos) {
                    callback(errorResponse(drogon::k422UnprocessableEntity, "invalid_reference",
                                           "A referenced record does not exist"));
                    return;
                }
                if (state == "23514" ||
                    message.find("violates check constraint") != std::string::npos) {
                    callback(errorResponse(drogon::k400BadRequest, "invalid_field",
                                           "One or more values are not allowed"));
                    return;
                }
            }
            LOG_ERROR << req->methodString() << " " << req->path() << " failed: " << ex.what();
            callback(errorResponse(drogon::k500InternalServerError, "internal_error",
                                   "Something went wrong"));
        });

    drogon::app().setCustomErrorHandler(
        [](drogon::HttpStatusCode code, const drogon::HttpRequestPtr &req) {
            // Single-page app: any unknown GET outside /api is a client-side route, so it gets
            // index.html and the browser router takes over.
            const auto &web = erp::http::settings().webRoot;
            if (code == drogon::k404NotFound && req && req->method() == drogon::Get &&
                !web.empty() && req->path().rfind("/api/", 0) != 0) {
                auto resp = drogon::HttpResponse::newFileResponse(web + "/index.html");
                resp->addHeader("Cache-Control", "no-cache");
                return resp;
            }
            return erp::http::errorResponse(code,
                                            code == drogon::k404NotFound ? "not_found" : "error",
                                            code == drogon::k404NotFound ? "No such endpoint"
                                                                         : "Request failed");
        });
}

void installSecurityHeaders() {
    drogon::app().registerPreSendingAdvice(
        [](const drogon::HttpRequestPtr &req, const drogon::HttpResponsePtr &resp) {
            resp->addHeader("X-Content-Type-Options", "nosniff");
            resp->addHeader("X-Frame-Options", "DENY");
            resp->addHeader("Referrer-Policy", "no-referrer");
            if (req->path().rfind("/api/", 0) != 0) {
                resp->addHeader("Content-Security-Policy",
                                "default-src 'self'; img-src 'self' data:; style-src 'self'; "
                                "style-src-attr 'unsafe-inline'; "
                                "script-src 'self'; connect-src 'self'; frame-ancestors 'none'; "
                                "base-uri 'none'; form-action 'self'");
            }
        });
}

int createAdmin(const erp::core::Config &cfg, const std::string &email,
                const std::string &fullName) {
    const char *password = std::getenv("ERP_ADMIN_PASSWORD");
    if (!password) {
        std::cerr << "Set ERP_ADMIN_PASSWORD to the new account's password.\n";
        return 2;
    }
    if (auto problem = erp::core::checkPasswordPolicy(password)) {
        std::cerr << "Password rejected: " << *problem << " (minimum 12 characters)\n";
        return 2;
    }
    const std::string normalized = erp::core::toLower(erp::core::trim(email));
    if (!erp::core::isPlausibleEmail(normalized)) {
        std::cerr << "Email address is not valid.\n";
        return 2;
    }
    try {
        if (PQping((cfg.pgConnectionString() + " connect_timeout=5").c_str()) != PQPING_OK) {
            std::cerr << "Cannot reach the database at " << cfg.dbHost << ":" << cfg.dbPort << "\n";
            return 1;
        }
        auto db = drogon::orm::DbClient::newPgClient(cfg.pgConnectionString(), 1);
        // One statement, so the account, its owner role and the audit record are atomic
        // (a client-side transaction could be cut short when this short-lived client exits).
        const auto rows = db->execSqlSync(
            "WITH u AS ("
            "  INSERT INTO users (email, full_name, password_hash, department_id) "
            "  VALUES ($1, $2, $3, (SELECT id FROM departments WHERE code = 'management')) "
            "  RETURNING id), "
            "r AS (INSERT INTO user_roles (user_id, role_id) "
            "  SELECT u.id, roles.id FROM u, roles WHERE roles.code = 'owner'), "
            "a AS (INSERT INTO audit_log (action, entity_type, entity_id, ip) "
            "  SELECT 'user.create_admin', 'user', u.id::text, 'cli' FROM u) "
            "SELECT id FROM u",
            normalized, erp::core::trim(fullName), erp::core::hashPassword(password));
        const auto id = rows[0]["id"].as<std::string>();
        std::cout << "Created owner account " << normalized << " (" << id << ")\n";
        return 0;
    } catch (const std::exception &ex) {
        if (std::string(ex.what()).find("violates unique constraint") != std::string::npos) {
            std::cerr << "An account with that email already exists.\n";
        } else {
            std::cerr << "Failed: " << ex.what() << "\n";
        }
    }
    return 1;
}

}  // namespace

int main(int argc, char *argv[]) {
    erp::core::Config cfg;
    try {
        cfg = erp::core::Config::fromEnvironment();
    } catch (const std::exception &ex) {
        std::cerr << "Configuration error: " << ex.what() << "\n";
        return 2;
    }

    if (argc >= 2 && std::string(argv[1]) == "create-admin") {
        if (argc != 4) {
            std::cerr << "Usage: erp-server create-admin EMAIL \"FULL NAME\"\n";
            return 2;
        }
        return createAdmin(cfg, argv[2], argv[3]);
    }
    if (argc >= 2) {
        std::cerr << "Unknown command: " << argv[1] << "\n";
        return 2;
    }

    erp::http::setSettings(cfg);

    drogon::orm::PostgresConfig pg{};
    pg.host = cfg.dbHost;
    pg.port = cfg.dbPort;
    pg.databaseName = cfg.dbName;
    pg.username = cfg.dbUser;
    pg.password = cfg.dbPassword;
    pg.connectionNumber = cfg.dbConnections;
    pg.name = "default";
    pg.isFast = false;
    pg.timeout = 10.0;
    pg.autoBatch = false;

    installErrorHandling();
    installSecurityHeaders();

    // Housekeeping: drop sessions that expired or were revoked more than 7 days ago.
    drogon::app().registerBeginningAdvice([] {
        drogon::app().getLoop()->runEvery(3600.0, [] {
            drogon::app().getDbClient()->execSqlAsync(
                "DELETE FROM sessions WHERE COALESCE(revoked_at, expires_at) < now() - interval '7 days'",
                [](const drogon::orm::Result &r) {
                    if (r.affectedRows() > 0) {
                        LOG_INFO << "Removed " << r.affectedRows() << " old sessions";
                    }
                },
                [](const drogon::orm::DrogonDbException &e) {
                    LOG_WARN << "Session cleanup failed: " << e.base().what();
                });
        });
    });

    if (!cfg.webRoot.empty()) {
        drogon::app().setDocumentRoot(cfg.webRoot);
        drogon::app().setStaticFilesCacheTime(3600);
        LOG_INFO << "Serving web app from " << cfg.webRoot;
    }

    LOG_INFO << "erp-server listening on " << cfg.httpHost << ":" << cfg.httpPort;
    drogon::app()
        .setLogLevel(trantor::Logger::kInfo)
        .addListener(cfg.httpHost, cfg.httpPort)
        .setThreadNum(cfg.threads)
        .setClientMaxBodySize(10 * 1024 * 1024)
        .enableServerHeader(false)
        .addDbClient(pg)
        .run();
    return 0;
}
