package org.shelf.phone

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import java.net.Socket
import java.security.KeyPairGenerator
import java.security.KeyStore
import java.security.Principal
import java.security.PrivateKey
import java.security.cert.CertificateException
import java.security.cert.X509Certificate
import java.security.spec.ECGenParameterSpec
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec
import javax.net.ssl.SSLContext
import javax.net.ssl.SSLEngine
import javax.net.ssl.X509ExtendedKeyManager
import javax.net.ssl.X509TrustManager
import javax.security.auth.x500.X500Principal
import org.shelf.phone.protocol.Pairing

/** This phone's key. It is made in Android's keystore and can't leave it. */
object Keys {
    private const val NAME = "phone"
    private const val KEPT = "kept"
    private const val GCM = "AES/GCM/NoPadding"
    private val store: KeyStore get() = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }

    @Synchronized private fun entry(): KeyStore.PrivateKeyEntry {
        (store.getEntry(NAME, null) as? KeyStore.PrivateKeyEntry)?.let { return it }
        KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_EC, "AndroidKeyStore").apply {
            initialize(KeyGenParameterSpec.Builder(NAME, KeyProperties.PURPOSE_SIGN).setAlgorithmParameterSpec(ECGenParameterSpec("secp256r1"))
                .setDigests(KeyProperties.DIGEST_SHA256, KeyProperties.DIGEST_NONE).setCertificateSubject(X500Principal("CN=Shelf Phone")).build())
        }.generateKeyPair()
        return store.getEntry(NAME, null) as KeyStore.PrivateKeyEntry
    }

    val hash: ByteArray get() = Pairing.sha(entry().certificate.encoded)

    /** After unpairing: the next PC meets a phone nobody can recognise, and what was kept from the old one can't be opened any more */
    @Synchronized fun renew() { store.deleteEntry(NAME); store.deleteEntry(KEPT) }

    @Synchronized private fun kept(): SecretKey = (store.getKey(KEPT, null) as? SecretKey) ?: KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore").apply {
        init(KeyGenParameterSpec.Builder(KEPT, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT).setKeySize(256)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).build())
    }.generateKey()

    /** AES-GCM; the keystore picks a new nonce each time, which goes in front */
    fun seal(data: ByteArray): ByteArray = Cipher.getInstance(GCM).run { init(Cipher.ENCRYPT_MODE, kept()); iv + doFinal(data) }
    fun open(sealed: ByteArray): ByteArray = Cipher.getInstance(GCM).run { init(Cipher.DECRYPT_MODE, kept(), GCMParameterSpec(128, sealed, 0, 12)); doFinal(sealed, 12, sealed.size - 12) }

    /** TLS 1.3 with this phone's certificate. `pin` is the hash the PC's must have; without one (comparing digits) `seen` gets it, and the digits decide. */
    fun tls(pin: ByteArray?, seen: (ByteArray) -> Unit): SSLContext {
        val mine = entry()
        val key = object : X509ExtendedKeyManager() {
            override fun chooseClientAlias(types: Array<String>?, issuers: Array<Principal>?, socket: Socket?) = NAME
            override fun chooseEngineClientAlias(types: Array<String>?, issuers: Array<Principal>?, engine: SSLEngine?) = NAME
            override fun getClientAliases(type: String?, issuers: Array<Principal>?) = arrayOf(NAME)
            override fun getServerAliases(type: String?, issuers: Array<Principal>?): Array<String>? = null
            override fun chooseServerAlias(type: String?, issuers: Array<Principal>?, socket: Socket?): String? = null
            override fun getCertificateChain(alias: String?) = arrayOf(mine.certificate as X509Certificate)
            override fun getPrivateKey(alias: String?): PrivateKey = mine.privateKey
        }
        val trust = @Suppress("CustomX509TrustManager") object : X509TrustManager {
            override fun checkClientTrusted(chain: Array<X509Certificate>?, type: String?) = throw CertificateException()
            override fun checkServerTrusted(chain: Array<X509Certificate>?, type: String?) {
                val hash = Pairing.sha(chain?.firstOrNull()?.encoded ?: throw CertificateException())
                if (pin != null && !Pairing.same(pin, hash)) throw CertificateException("another PC")
                seen(hash)
            }
            override fun getAcceptedIssuers() = emptyArray<X509Certificate>()
        }
        return SSLContext.getInstance("TLSv1.3").apply { init(arrayOf(key), arrayOf(trust), null) }
    }
}
