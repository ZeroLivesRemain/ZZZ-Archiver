#pragma once

// Public half of the key that signs program updates (tools/update/update-public-key.pem).
// The private half lives only in the repository's Actions secret ARCHIVER_UPDATE_KEY; the release workflow signs
// update.json with it, and the Archiver installs an update only if that signature checks out against this key.
namespace update {
	inline constexpr const char publicKeyPem[] = R"(-----BEGIN PUBLIC KEY-----
MIIBojANBgkqhkiG9w0BAQEFAAOCAY8AMIIBigKCAYEAovils2eg8JxBeBR6sPV2
9itJkVYU7NpgXGzMSWJ9Ng8M09t9yaQCXiTLuYAql3yRVlpJWgRdkOqpxVitwl/q
msxgovmroNEW0OJuMfl1a2y231T0saMMfzdyJ0qyEEiJHX7qdy6i7+1IFWhoyyqs
T4eUqvPXZ25xmL7xGbMbjWf/zjw5KQfpKANllwA0wiT+kr+ccSFNRTnhurSVudw9
avSA+eKIY/hY/PzBMXyjcUz9BLN2r4L9ZC4gN4YcftwIdThfonpOankJtY/Vm9tX
UfyyqY7lchkcbJU+p7VzQj4mRQIZpcQzS77HgrZNPn0CEpD713bQ36H6Qi+02wFa
udrQhiIiyQwHO3SpdewgPpMrXJJJGehzMMH9CV+j0NkQNeKtBvcb7pO0whsPKcy/
vOnGZ472HXrY+qhbTKa9hfdNOpsNSfdzWNGWmjLAB3EUrg0pkQZV7a7527QnRY+e
hHty8S2wTQZ4jL+NfkcBH4yoPRxWP7rpSLxCu6N8Uf35AgMBAAE=
-----END PUBLIC KEY-----
)";
}// namespace update
