idf_component_register(
    SRCS "tailscale_service.c" "tailscale_rules.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES camm2325__microlink network_service nvs_flash esp_timer
)
