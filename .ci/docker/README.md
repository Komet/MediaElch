# MediaElch Docker builds

This directory contains Dockerfiles for the purpose of building
and testing MediaElch on different operating systems.

They are only partially integrated into our CI.

## Usage

```sh
./docker-build-all.sh            # Build MediaElch with all Docker images
./docker-build-dist.sh <distro>  # Build MediaElch with specific Docker image
```

Note that these scripts will create their build folders in `MediaElch/build/build-distro`.
You may wish to delete the build directory prior to executing above scripts.

## Linux CI Docker Image

`Dockerfile.ci.linux` is meant for our Jenkins pipeline.  It is rather large
and contains a lot of tools for testing purposes.

See `publish_images_to_dockerhub.sh` for more details.

## Windows MXE

The Windows MXE docker image is handled differently. It takes more than
an hour on my 24 core machine to build the image. Because of that I pushed it
to <https://hub.docker.com/repository/docker/mediaelch/mediaelch-ci-win>

```sh
cd ./.ci/docker
# Build Image
docker build --pull --no-cache -t mediaelch/mediaelch-ci-win:qt5 -f Dockerfile.ci.qt5.windows .
docker build --pull --no-cache -t mediaelch/mediaelch-ci-win:qt6 -f Dockerfile.ci.qt6.windows .
# Push
docker push mediaelch/mediaelch-ci-win:qt5
docker push mediaelch/mediaelch-ci-win:qt6
```

MXE tracks the latest upstream revision. Use `--no-cache` to refresh its checkout;
`--pull` alone only refreshes the Debian base image.

Build and package a Windows Qt5 test release from the repository root:

```sh
./.ci/win/build_windows_release_qt5_in_docker.sh
./.ci/win/package_windows_qt5_in_docker.sh
```

The image is updated automatically by two
[Jenkins](../jenkins/BuildDockerMxeImageQt5.groovy)
[jobs](../jenkins/BuildDockerMxeImageQt6.groovy).
