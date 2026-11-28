#pragma once

namespace Katabasis
{

// Common constants
const gchar ENCRYPTION_KEY[] = "12345678";
const gchar MIME_TYPE_XFORM[] = "application/x-www-form-urlencoded";
const gchar MIME_TYPE_JSON[] = "application/json";

// OAuth 1/1.1 Request Parameters
const gchar OAUTH_CALLBACK[] = "oauth_callback";
const gchar OAUTH_CONSUMER_KEY[] = "oauth_consumer_key";
const gchar OAUTH_NONCE[] = "oauth_nonce";
const gchar OAUTH_SIGNATURE[] = "oauth_signature";
const gchar OAUTH_SIGNATURE_METHOD[] = "oauth_signature_method";
const gchar OAUTH_TIMESTAMP[] = "oauth_timestamp";
const gchar OAUTH_VERSION[] = "oauth_version";
// OAuth 1/1.1 Response Parameters
const gchar OAUTH_TOKEN[] = "oauth_token";
const gchar OAUTH_TOKEN_SECRET[] = "oauth_token_secret";
const gchar OAUTH_CALLBACK_CONFIRMED[] = "oauth_callback_confirmed";
const gchar OAUTH_VERFIER[] = "oauth_verifier";

// OAuth 2 Request Parameters
const gchar OAUTH2_RESPONSE_TYPE[] = "response_type";
const gchar OAUTH2_CLIENT_ID[] = "client_id";
const gchar OAUTH2_CLIENT_SECRET[] = "client_secret";
const gchar OAUTH2_USERNAME[] = "username";
const gchar OAUTH2_PASSWORD[] = "password";
const gchar OAUTH2_REDIRECT_URI[] = "redirect_uri";
const gchar OAUTH2_SCOPE[] = "scope";
const gchar OAUTH2_GRANT_TYPE_CODE[] = "code";
const gchar OAUTH2_GRANT_TYPE_TOKEN[] = "token";
const gchar OAUTH2_GRANT_TYPE_PASSWORD[] = "password";
const gchar OAUTH2_GRANT_TYPE_DEVICE[] = "urn:ietf:params:oauth:grant-type:device_code";
const gchar OAUTH2_GRANT_TYPE[] = "grant_type";
const gchar OAUTH2_API_KEY[] = "api_key";
const gchar OAUTH2_STATE[] = "state";
const gchar OAUTH2_CODE[] = "code";

// OAuth 2 Response Parameters
const gchar OAUTH2_ACCESS_TOKEN[] = "access_token";
const gchar OAUTH2_REFRESH_TOKEN[] = "refresh_token";
const gchar OAUTH2_EXPIRES_IN[] = "expires_in";
const gchar OAUTH2_DEVICE_CODE[] = "device_code";
const gchar OAUTH2_USER_CODE[] = "user_code";
const gchar OAUTH2_VERIFICATION_URI[] = "verification_uri";
const gchar OAUTH2_VERIFICATION_URL[] = "verification_url"; // Google sign-in
const gchar OAUTH2_VERIFICATION_URI_COMPLETE[] = "verification_uri_complete";
const gchar OAUTH2_INTERVAL[] = "interval";

// Parameter values
const gchar AUTHORIZATION_CODE[] = "authorization_code";

// Standard HTTP headers
const gchar HTTP_HTTP_HEADER[] = "HTTP";
const gchar HTTP_AUTHORIZATION_HEADER[] = "Authorization";

}
