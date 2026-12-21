# El certificado y la clave se generan en la compilación si no existen y NO se
# versionan (ver tools/certs/gen_cert.sh). Cada unidad debe tener los suyos.
set(cert_dir "${CMAKE_CURRENT_LIST_DIR}/certs")
# El generador vive en tools/certs/ de la raíz del repositorio. Si este árbol se
# compila de forma aislada (solo la carpeta del firmware), se busca también en
# firmware/esp32s3_axtarget_care/tools/certs/.
set(gen_cert "")
foreach(candidate
        "${CMAKE_CURRENT_LIST_DIR}/../../../../tools/certs/gen_cert.sh"
        "${CMAKE_CURRENT_LIST_DIR}/../../tools/certs/gen_cert.sh")
    if(EXISTS "${candidate}")
        set(gen_cert "${candidate}")
        break()
    endif()
endforeach()

if(NOT EXISTS "${cert_dir}/servercert.pem" OR NOT EXISTS "${cert_dir}/prkey.pem")
    if(gen_cert STREQUAL "")
        message(FATAL_ERROR "No se encontró tools/certs/gen_cert.sh para generar el certificado TLS")
    endif()
    execute_process(
        COMMAND bash "${gen_cert}" "${cert_dir}"
        RESULT_VARIABLE cert_result
        OUTPUT_QUIET)
    if(NOT cert_result EQUAL 0)
        message(FATAL_ERROR "No se pudo generar el certificado TLS: ejecuta tools/certs/gen_cert.sh")
    endif()
endif()

idf_component_register(
    SRCS "axt_net.c"
    INCLUDE_DIRS "include"
    REQUIRES axt_board axt_storage axt_events axt_max30102 axt_voice axt_ble
             esp_https_server esp_wifi esp_netif esp_event mdns mbedtls
    EMBED_TXTFILES "${cert_dir}/servercert.pem" "${cert_dir}/prkey.pem"
)
