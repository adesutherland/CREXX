# Keep both preparers and readers under one OS lock. The OS also releases
# it if CI interrupts the coordinator. Wait for the owner without a deadline.
file(LOCK "$ENV{CREXX_FIXTURE_LOCK}" GUARD PROCESS)
execute_process(COMMAND "$ENV{CREXX_FIXTURE_NODE}" "$ENV{CREXX_FIXTURE_DRIVER}"
    COMMAND_ERROR_IS_FATAL ANY)
