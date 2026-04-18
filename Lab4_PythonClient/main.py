import socket
import struct
import time


CMD_HELLO = 0x01
CMD_SEND_DATA = 0x02
CMD_START = 0x03
CMD_GET_STATUS = 0x04

RES_WELCOME = 0x81
RES_DATA_RECEIVED = 0x82
RES_STARTED = 0x83
RES_IN_PROGRESS = 0x84
RES_RESULT = 0x85


def recv_all(sock, n):
    data = bytearray()
    while len(data) < n:
        packet = sock.recv(n - len(data))
        if not packet:
            return None
        data.extend(packet)
    return data

def run_client():
    server_ip = "127.0.0.1"
    server_port = 8080

    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.connect((server_ip, server_port))
        print("Connected to server!")


        header = struct.pack('!BI', CMD_HELLO, 0)
        s.sendall(header)

        resp_header = recv_all(s, 5)
        tag, length = struct.unpack('!BI', resp_header)
        if tag == RES_WELCOME:
            print("[SERVER] RES_WELCOME. Handshake successful.")


        N = 3
        num_threads = 2
        matrix = [1, 2, 3, 4, 5, 6, 7, 8, 9]

        #  4(N) + 4(threads) + N*N*8(matrix elements)
        payload_size = 4 + 4 + (N * N * 8)

        s.sendall(struct.pack('!BI', CMD_SEND_DATA, payload_size))

        payload = struct.pack('!II', N, num_threads)
        for val in matrix:
            payload += struct.pack('!q', val)

        s.sendall(payload)

        resp_header = recv_all(s, 5)
        tag, _ = struct.unpack('!BI', resp_header)
        if tag == RES_DATA_RECEIVED:
            print("[SERVER] RES_DATA_RECEIVED.")

        s.sendall(struct.pack('!BI', CMD_START, 0))
        resp_header = recv_all(s, 5)
        tag, _ = struct.unpack('!BI', resp_header)
        if tag == RES_STARTED:
            print("[SERVER] RES_STARTED. Processing...")

        while True:
            input("\nPress ENTER to check status...")
            s.sendall(struct.pack('!BI', CMD_GET_STATUS, 0))

            resp_header = recv_all(s, 5)
            tag, length = struct.unpack('!BI', resp_header)

            if tag == RES_IN_PROGRESS:
                print("[SERVER] RES_IN_PROGRESS...")
            elif tag == RES_RESULT:
                print("[SERVER] RES_RESULT! Receiving data...")
                matrix_data = recv_all(s, length)
                results = struct.unpack(f'!{N * N}q', matrix_data)

                for i in range(N):
                    print("\t".join(map(str, results[i * N: (i + 1) * N])))
                break


if __name__ == "__main__":
    run_client()