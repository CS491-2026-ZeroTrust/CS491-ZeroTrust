#include "Crypto.hpp"

#include <botan/aead.h>
#include <botan/auto_rng.h>
#include <botan/data_src.h>
#include <botan/hash.h>
#include <botan/hex.h>
#include <botan/kdf.h>
#include <botan/mac.h>
#include <botan/ml_dsa.h>
#include <botan/ml_kem.h>
#include <botan/pkcs8.h>
#include <botan/pubkey.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace crypto {
namespace {

const auto dsaMode = Botan::ML_DSA_Mode::ML_DSA_6x5;
const auto kemMode = Botan::ML_KEM_Mode::ML_KEM_768;

Botan::RandomNumberGenerator& rng() {
	static thread_local Botan::AutoSeeded_RNG r; // one per thread, created on first use
	return r;
}

// Write to a temp file, then rename, so a crash cannot leave a half-written file
void write_private_file(const std::string& path, const std::string& text) {
	namespace fs = std::filesystem;
	const std::string tmp = path + ".tmp";
	{
		std::ofstream out(tmp, std::ios::trunc);
		if (!out) throw std::runtime_error("cannot write " + tmp);
		fs::permissions(tmp, fs::perms::owner_read | fs::perms::owner_write); // before any secret goes in
		out << text;
		if (!out.flush()) throw std::runtime_error("cannot write " + tmp);
	} // the file closes here
	fs::rename(tmp, path);
}

Bytes gcm_nonce(std::uint64_t counter) {
	Bytes n(12, 0);
	for (int i = 0; i < 8; ++i) n[11 - i] = static_cast<std::uint8_t>(counter >> (8 * i));
	return n;
}

} // namespace

Bytes to_bytes(std::string_view text) { return Bytes(text.begin(), text.end()); }
Bytes random_bytes(std::size_t n) { return rng().random_vec<Bytes>(n); }

Bytes sha256(View data) {
	auto h = Botan::HashFunction::create_or_throw("SHA-256");
	h->update(data);
	return h->final_stdvec();
}

UID uid_of(View public_key) {
	const Bytes h = sha256(public_key);
	UID uid{};
	std::copy(h.begin(), h.end(), uid.begin());
	return uid;
}

Bytes pack(std::initializer_list<View> fields) {
	Bytes out;
	for (View f : fields) {
		for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(f.size() >> shift));
		out.insert(out.end(), f.begin(), f.end());
	}
	return out;
}

std::optional<std::vector<Bytes>> unpack(View data, std::size_t field_count) {
	std::vector<Bytes> fields;
	while (fields.size() < field_count) {
		if (data.size() < 4) return std::nullopt; // nullopt = "no value"
		std::size_t len = 0;
		for (int i = 0; i < 4; ++i) len = len << 8 | data[i];
		data = data.subspan(4);
		if (data.size() < len) return std::nullopt;
		fields.emplace_back(data.begin(), data.begin() + len);
		data = data.subspan(len);
	}
	if (!data.empty()) return std::nullopt;
	return fields;
}

Secret derive_key(const Secret& shared, View salt, std::string_view label) {
	auto kdf = Botan::KDF::create_or_throw("HKDF(SHA-256)");
	const Bytes info = to_bytes(label);
	return kdf->derive_key(32, shared, salt, info);
}

Bytes mac(const Secret& key, View data) {
	auto m = Botan::MessageAuthenticationCode::create_or_throw("HMAC(SHA-256)");
	m->set_key(key);
	m->update(data);
	return m->final_stdvec();
}

bool mac_ok(const Secret& key, View data, View tag) {
	auto m = Botan::MessageAuthenticationCode::create_or_throw("HMAC(SHA-256)");
	m->set_key(key);
	m->update(data);
	return m->verify_mac(tag); // constant-time compare
}

Bytes seal(const Secret& key, std::uint64_t counter, View aad, View plaintext) {
	auto aead = Botan::AEAD_Mode::create_or_throw("AES-256/GCM", Botan::Cipher_Dir::Encryption);
	aead->set_key(key);
	aead->set_associated_data(aad);
	aead->start(gcm_nonce(counter));
	Secret buf(plaintext.begin(), plaintext.end());
	aead->finish(buf); // encrypts in place and appends the tag
	return Bytes(buf.begin(), buf.end());
}

std::optional<Bytes> open(const Secret& key, std::uint64_t counter, View aad, View sealed) {
	try {
		auto aead = Botan::AEAD_Mode::create_or_throw("AES-256/GCM", Botan::Cipher_Dir::Decryption);
		aead->set_key(key);
		aead->set_associated_data(aad);
		aead->start(gcm_nonce(counter));
		Secret buf(sealed.begin(), sealed.end());
		aead->finish(buf); // throws if the tag is wrong
		return Bytes(buf.begin(), buf.end());
	} catch (const std::exception&) {
		return std::nullopt;
	}
}

KemKey::KemKey() {
	auto key = std::make_unique<Botan::ML_KEM_PrivateKey>(rng(), kemMode);
	public_ = key->public_key_bits();
	key_ = std::move(key); // std::move hands ownership over; `key` is empty afterwards
}
KemKey::~KemKey() = default;

Secret KemKey::decapsulate(View ciphertext) const {
	Botan::PK_KEM_Decryptor dec(*key_, rng(), "Raw");
	return dec.decrypt(ciphertext, 32);
}

Encapsulation encapsulate(View kem_public_key) {
	Botan::ML_KEM_PublicKey pk(kem_public_key, kemMode);
	Botan::PK_KEM_Encryptor enc(pk, "Raw");
	const auto result = enc.encrypt(rng(), 32);
	const auto& ct = result.encapsulated_shared_key();
	return {Bytes(ct.begin(), ct.end()), result.shared_key()};
}

Identity::Identity(std::unique_ptr<Botan::Private_Key> key) : key_(std::move(key)) {
	if (key_->algo_name() != "ML-DSA") throw std::runtime_error("identity file is not an ML-DSA key");
	public_ = key_->public_key_bits();
	uid_ = uid_of(public_);
}
Identity::Identity(Identity&&) noexcept = default;
Identity::~Identity() = default;

Identity Identity::load_or_create(const std::string& path, const std::string& passphrase) {
	if (std::filesystem::exists(path)) {
		Botan::DataSource_Stream in(path);
		auto key = passphrase.empty() ? Botan::PKCS8::load_key(in) : Botan::PKCS8::load_key(in, passphrase);
		return Identity(std::move(key));
	}
	auto key = std::make_unique<Botan::ML_DSA_PrivateKey>(rng(), dsaMode);
	const std::string pem = passphrase.empty() ? Botan::PKCS8::PEM_encode(*key)
	                                           : Botan::PKCS8::PEM_encode(*key, rng(), passphrase);
	write_private_file(path, pem);
	return Identity(std::move(key));
}

Bytes Identity::sign(View message) const {
	Botan::PK_Signer signer(*key_, rng(), "Randomized");
	return signer.sign_message(message, rng());
}

bool verify(View public_key, View message, View signature) {
	try {
		Botan::ML_DSA_PublicKey pk(public_key, dsaMode);
		Botan::PK_Verifier verifier(pk, "");
		return verifier.verify_message(message, signature);
	} catch (const std::exception&) {
		return false;
	}
}

TrustStore::TrustStore(std::string path) : path_(std::move(path)) {
	std::ifstream in(path_);
	for (std::string line; std::getline(in, line);) {
		if (line.empty()) continue;
		const Bytes key = Botan::hex_decode(line);
		keys_[uid_of(key)] = key;
	}
}

const Bytes* TrustStore::find(const UID& uid) const {
	const auto it = keys_.find(uid); // `it` behaves like a pointer to a {first, second} pair
	return it == keys_.end() ? nullptr : &it->second;
}

void TrustStore::add(View public_key) {
	keys_[uid_of(public_key)] = Bytes(public_key.begin(), public_key.end());
	save();
}

void TrustStore::remove(const UID& uid) {
	if (keys_.erase(uid)) save();
}

std::vector<UID> TrustStore::peers() const {
	std::vector<UID> out;
	for (const auto& [uid, key] : keys_) out.push_back(uid);
	return out;
}

void TrustStore::save() const {
	std::ostringstream text;
	for (const auto& [uid, key] : keys_) text << Botan::hex_encode(key) << '\n';
	write_private_file(path_, text.str());
}

} // namespace crypto
