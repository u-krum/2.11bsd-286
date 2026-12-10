# The PCjs page, with the system on it, served by nginx.
#
# Build from the top of this tree, once the page's files are made:
#
#     make -C sys pcjs-site
#     docker build -f tools/pcjs/Dockerfile -t bsd286-pcjs .
#     docker run --rm -p 8286:80 bsd286-pcjs
#
# and open http://127.0.0.1:8286/.  (make -C sys pcjs-docker does the first
# two.)  What goes in is only sys/build/pcjs-site and nginx.conf
# (Dockerfile.dockerignore).  The page's files include IBM's ROMs: see
# docs/PCJS.md before putting the image anywhere others can pull it.
FROM nginx:alpine
COPY tools/pcjs/nginx.conf /etc/nginx/conf.d/default.conf
COPY sys/build/pcjs-site/ /usr/share/nginx/html/
EXPOSE 80
