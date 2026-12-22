// Crypto primitives, identity keys and the list of paired peers. No networking in here.
#ifndef CRYPTO_HPP
#define CRYPTO_HPP

#include "NetworkManager.hpp" // only for UID

#include <botan/secmem.h>

#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Botan { class Private_Key; }

namespace crypto {

using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;
using Secret = Botan::secure_vector<std::uint8_t>; // auto-zeroed on free

Bytes to_bytes(std::string_view text);
Bytes random_bytes(std::size_t n);
Bytes sha256(View data);
UID uid_of(View identity_public_key); // UID = SHA-256(public key)

// Length-prefixed fields. Used for wire messages AND for everything that is hashed or signed,
// so that ("ab","c") can never look the same as ("a","bc").
Bytes pack(std::initializer_list<View> fields);
std::optional<std::vector<Bytes>> unpack(View data, std::size_t field_count);

Secret derive_key(const Secret& shared, View salt, std::string_view label); // HKDF-SHA256, 32 bytes
Bytes mac(const Secret& key, View data);                                    // HMAC-SHA256
bool mac_ok(const Secret& key, View data, View tag);

// AES-256-GCM. The counter is the nonce: NEVER seal twice with the same key and counter.
Bytes seal(const Secret& key, std::uint64_t counter, View aad, View plaintext);
std::optional<Bytes> open(const Secret& key, std::uint64_t counter, View aad, View sealed); // nullopt = forged

// ML-KEM-768. A KemKey is a throwaway key pair.
class KemKey {
public:
	KemKey();
	~KemKey();
	const Bytes& public_key() const { return public_; }
	// wrong secret gives implicit rejection
	Secret decapsulate(View ciphertext) const;
private:
	std::unique_ptr<Botan::Private_Key> key_;
	Bytes public_;
};
struct Encapsulation { Bytes ciphertext; Secret secret; };
Encapsulation encapsulate(View kem_public_key); // throws on a malformed key

// ML-DSA-65 long-term identity
class Identity {
public:
	// First boot creates the key and saves it
	// An existing but unreadable file throws
	static Identity load_or_create(const std::string& path, const std::string& passphrase = "");
	Identity(Identity&&) noexcept;
	~Identity();

	const UID& uid() const { return uid_; }
	const Bytes& public_key() const { return public_; }
	Bytes sign(View message) const;
private:
	explicit Identity(std::unique_ptr<Botan::Private_Key> key);
	std::unique_ptr<Botan::Private_Key> key_;
	Bytes public_;
	UID uid_;
};
bool verify(View identity_public_key, View message, View signature); // false on problem

// Paired peers, one hex public key per line. PROTECT THIS FILE!: whoever edits it can add a peer.
class TrustStore {
public:
	explicit TrustStore(std::string path);
	const Bytes* find(const UID& uid) const; // nullptr = not paired
	void add(View public_key);
	void remove(const UID& uid);
	std::vector<UID> peers() const;
private:
	void save() const;
	std::string path_;
	std::map<UID, Bytes> keys_;
};

} // namespace crypto
#endif
