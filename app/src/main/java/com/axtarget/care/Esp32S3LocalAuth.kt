package com.axtarget.care

import android.content.Context
import android.content.SharedPreferences
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import java.nio.charset.StandardCharsets
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.spec.GCMParameterSpec

/**
 * Token de la API HTTPS del ESP32-S3, cifrado con una clave no exportable de
 * Android Keystore. Igual que [UnoQLocalAuth] pero con alias y preferencias
 * propias, para que ambas pulseras puedan convivir sin sobrescribirse.
 *
 * El token se recibe por BLE ya cifrado (característica NET, que exige enlace
 * cifrado) y nunca se guarda en claro.
 */
internal object Esp32S3LocalAuth {
    private const val PREFS = "axtarget_native"
    private const val TOKEN_KEY = "esp32s3_api_token_encrypted"
    private const val KEY_ALIAS = "axtarget_esp32s3_local_api"
    private const val TRANSFORMATION = "AES/GCM/NoPadding"
    private const val MIN_TOKEN_BYTES = 32
    private const val GCM_IV_BYTES = 12
    private const val GCM_TAG_BITS = 128

    fun isValidToken(token: String): Boolean = token == token.trim() &&
        token.toByteArray(StandardCharsets.UTF_8).size >= MIN_TOKEN_BYTES &&
        token.none(Char::isWhitespace)

    fun saveToken(context: Context, token: String) {
        require(isValidToken(token)) { "El token debe tener al menos 32 bytes y no contener espacios." }
        val editor = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
        putEncryptedToken(editor, context, token)
        check(editor.commit()) { "No se pudo guardar el token del ESP32-S3." }
    }

    internal fun putEncryptedToken(editor: SharedPreferences.Editor, context: Context, token: String) {
        require(isValidToken(token)) { "El token debe tener al menos 32 bytes y no contener espacios." }
        editor.putString(TOKEN_KEY, encryptToken(context, token))
    }

    private fun encryptToken(context: Context, token: String): String {
        val scope = AccountStorage.key(context).toByteArray(StandardCharsets.UTF_8)
        val cipher = Cipher.getInstance(TRANSFORMATION).apply {
            init(Cipher.ENCRYPT_MODE, secretKey())
            updateAAD(scope)
        }
        val encrypted = cipher.doFinal(token.toByteArray(StandardCharsets.UTF_8))
        return Base64.encodeToString(cipher.iv + encrypted, Base64.NO_WRAP)
    }

    fun token(context: Context): String? = runCatching {
        val encoded = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getString(TOKEN_KEY, null) ?: return null
        val packed = Base64.decode(encoded, Base64.NO_WRAP)
        require(packed.size > GCM_IV_BYTES)
        val scope = AccountStorage.key(context).toByteArray(StandardCharsets.UTF_8)
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.DECRYPT_MODE, secretKey(), GCMParameterSpec(GCM_TAG_BITS, packed.copyOfRange(0, GCM_IV_BYTES)))
        cipher.updateAAD(scope)
        cipher.doFinal(packed.copyOfRange(GCM_IV_BYTES, packed.size)).toString(StandardCharsets.UTF_8)
            .takeIf(::isValidToken)
    }.getOrNull()

    private fun secretKey(): java.security.Key = (KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        .getKey(KEY_ALIAS, null) ?: KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore").run {
            init(KeyGenParameterSpec.Builder(KEY_ALIAS, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setRandomizedEncryptionRequired(true)
                .build())
            generateKey()
        })
}
