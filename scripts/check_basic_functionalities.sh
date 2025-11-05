#!/bin/bash

main () {
    COMMAND=$1
    case $COMMAND in
        nop)
            nop
            ;;
        echo)
            echo
            ;;
        help)
            help
            ;;
        *)
            echo Unknown command: $COMMAND. Try ${SCRIPT}
            ;;
    esac
}