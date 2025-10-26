#!/bin/bash

# WebSocket Server Manager Script
# Usage: ./start_server.sh [start|stop|restart|status]

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SERVER_EXEC="$SCRIPT_DIR/build/websocket_server"
PID_FILE="$SCRIPT_DIR/server.pid"
LOG_FILE="$SCRIPT_DIR/server.log"

MAX_RESTARTS=10
RESTART_DELAY=3

start_server() {
    if [ -f "$PID_FILE" ]; then
        PID=$(cat "$PID_FILE")
        if kill -0 "$PID" 2>/dev/null; then
            echo "Server is already running with PID $PID"
            return 1
        else
            echo "Removing stale PID file"
            rm -f "$PID_FILE"
        fi
    fi

    echo "Starting WebSocket server..."
    echo "Logs: $LOG_FILE"
    
    # Запускаем в фоновом режиме с перенаправлением вывода
    nohup "$SERVER_EXEC" >> "$LOG_FILE" 2>&1 &
    SERVER_PID=$!
    
    echo $SERVER_PID > "$PID_FILE"
    echo "Server started with PID $SERVER_PID"
    
    # Ждем немного и проверяем, что сервер запустился
    sleep 2
    if kill -0 "$SERVER_PID" 2>/dev/null; then
        echo " Server started successfully"
        return 0
    else
        echo " Server failed to start"
        rm -f "$PID_FILE"
        return 1
    fi
}

stop_server() {
    if [ ! -f "$PID_FILE" ]; then
        echo "No PID file found. Is the server running?"
        return 1
    fi

    PID=$(cat "$PID_FILE")
    if kill -0 "$PID" 2>/dev/null; then
        echo "Stopping server with PID $PID..."
        kill -TERM "$PID"
        
        # Ждем завершения
        for i in {1..10}; do
            if kill -0 "$PID" 2>/dev/null; then
                sleep 1
            else
                break
            fi
        done
        
        if kill -0 "$PID" 2>/dev/null; then
            echo "Server not responding to TERM, forcing kill..."
            kill -KILL "$PID"
        fi
        
        rm -f "$PID_FILE"
        echo " Server stopped"
        return 0
    else
        echo "No running server found with PID $PID"
        rm -f "$PID_FILE"
        return 1
    fi
}

server_status() {
    if [ -f "$PID_FILE" ]; then
        PID=$(cat "$PID_FILE")
        if kill -0 "$PID" 2>/dev/null; then
            echo " Server is running with PID $PID"
            return 0
        else
            echo " Server PID file exists but process not found"
            rm -f "$PID_FILE"
            return 1
        fi
    else
        echo " Server is not running"
        return 1
    fi
}

case "$1" in
    start)
        start_server
        ;;
    stop)
        stop_server
        ;;
    restart)
        stop_server
        sleep 2
        start_server
        ;;
    status)
        server_status
        ;;
    *)
        echo "Usage: $0 {start|stop|restart|status}"
        exit 1
        ;;
esac