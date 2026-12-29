#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stateless driver for a local Chat Completions server. No shell or file tools."""

import http.client
import json
import os
import sys


def main():
    request = json.load(sys.stdin)
    instructions = request.pop('system')
    body = {
        'model': os.environ['EVAL_MODEL'],
        'messages': [
            {'role': 'system', 'content': instructions},
            {'role': 'user', 'content': json.dumps(request, ensure_ascii=False)},
        ],
        'temperature': 0,
        'stream': False,
    }
    server = http.client.HTTPConnection('127.0.0.1', int(os.environ.get('EVAL_PORT', '11434')), timeout=110)
    try:
        server.request('POST', '/v1/chat/completions', json.dumps(body), {'Content-Type': 'application/json'})
        response = server.getresponse()
        if response.status != http.client.OK:
            sys.exit(f'Local model returned HTTP {response.status}')
        print(json.load(response)['choices'][0]['message']['content'])
    finally:
        server.close()


if __name__ == '__main__':
    main()
